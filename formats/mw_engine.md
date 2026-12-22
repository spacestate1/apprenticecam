# The ModuleWorks engine behind Mastercam 2017 Verify (SIM-MW1)

Survey for user decision SIM-MW1 (formats/user_decisions.md): decode the ModuleWorks engine and replace our own Verify engine
(viewer/verify.c, ours) step by step. Status 2026-12-19: survey (this file), the native oracle runs (`peloader --mwv`, section 6);
the port has not started (section 8 says why and what comes next).

Sources. DLLs in ~/mastercam-re/files. Managed callers decompiled with ilspycmd in ~/mastercam-re/dotnet (mwsimstreammanager:
McamVerification.cs, VerificationHelper.cs, KinematicTree.cs, SimulationStream.cs, -Module-.cs; mwubvsproxy:
IMachsimObjectBVListener.cs). Ghidra projects are in ~/mastercam-re/ghidra_mw: mwverifier is analysed, with 304 labels
mwvEngine_<Name> (labels_mwverifier.tsv); mwcncsim is analysed; the mwgeolib import was stopped part-way. machsim.dll is in
~/mastercam-re/ghidra_machsim. Dumps are in ~/mastercam-re/work/mw and are never committed:
- `*.exports.dem.txt`, `*.imp.<dll>.txt`, `*.funcs.tsv`, `*.vtables.txt`;
- `vt_mwMachSimVerifier.txt`, the 307 slots;
- `v_core.c`, the mwvEngine slots and their callees;
- `v_hot.c`, the cut hot path with caller trees;
- `v_field.c`, mwvFieldWorkpiece;
- `ms_tools.c`, machsim's tool constructors.

## 1. The DLLs

| DLL | version | .text | functions (.pdata) | RTTI types | exports | role |
|---|---|---|---|---|---|---|
| mwverifier.dll | 2016.04, rev 495700 | 10.4 MB | 33,439 (Ghidra 81,553 incl. thunks; 2,325 vtables) | 2,601 (Verifier 315, cadcam 298, boost 1,365, OpenMesh 56, Wm5 45) | 3,897 | stock model, cutting, compare, stock mesh, SOLID collision API |
| mwgeolib.dll | 2015.04 | 2.5 MB | 12,205 | 1,276 | 5,412 | cadcam geometry (meshes, contours, NURBS via NLib / TSNLib, IGES) |
| mwcncsim.dll | 2016.04 | 2.7 MB | 10,071 | 635 | 525 | machine kinematic tree (cncsim::mwStockNode, mwToolNode, CreateEngine) |
| mwcncsimvisualization.dll | 2016.04 | 2.2 MB | 7,810 | 598 | 376 | OpenGL display of the machine tree (mwCameraView, ...) |
| mwmsimcollisionchecker.dll | 2016.04 | 9.7 MB | 42,939 | 1,345 | 186 | machine collision checking (MachSim) |
| mwsimutil.dll | 2013.8.3 (VC110) | 8.4 MB | 24,887 | 2,277 | 10,315 | older shared utilities (MachSim side) |
| mwsupport.dll | 2016.04 | 0.3 MB | 1,975 | 100 | 12 | licence (CheckLicense, GetExpirationDate, IsEvaluation, SetLicenseFile, ...) |
| mwsimstreammanager.dll | 2016.04, C++/CLI | | 643 native methods | | 1,912 | Mastercam's managed glue (McamVerification, VerificationHelper, KinematicTree) |
| machsim.dll | 1.0.0.1 (May 27 2016) | 20.9 MB | | 1,807 | | Mastercam's MachSim chook; builds the cadcam tools (section 4) |

Third-party code compiled into mwverifier:
- boost.serialization;
- OpenMesh (decimation);
- Wild Magic 5 (Wm5 intersectors);
- SOLID (DT_* collision API, exported and used by mwsimstreammanager);
- qhull (qh_* strings).

**Imports between the DLLs** (`*.imp.*.txt`):
- mwsimstreammanager imports mwverifier (37, all DT_* SOLID), mwcncsim (76) and mwcncsimvisualization (12). It calls the verifier through
  LoadLibrary("mwVerifier.dll") and virtual slots, not imports.
- mwverifier imports only mwSupport!CheckLicense, plus the CRT, OpenGL, gdiplus, ole32 and VCOMP120 (OpenMP).
- mwgeolib imports NLib, 5axcore, TSNLib and mwHWIGES.
- mwcncsim imports mwSupport (2) and mwMSimCollisionChecker (15).
- mwcncsimvisualization imports mwCNCSim (82).
- mwubvsproxy imports no mw* DLL: it is the listener interface that machsim.dll calls.

## 2. How Mastercam drives it (mwubvsproxy, then mwsimstreammanager, then mwverifier)

1. MachSim (machsim.dll) streams the job to the listener IMachsimObjectBVListener (mwubvsproxy):
   - StartSession, SetUpfrontData, SetTolerances, SelectEngine(use5ax);
   - AddOperation, AddStock(mesh), AddFixture, AddWorkpiece;
   - SetTool(mwMcamToolInfo *, mwAutoPointer<mwTool const> *);
   - AddMove(s), EndSession.
2. VerificationHelper (around l.930), for each stock:
   1. `new McamVerification`, then InitializeVerifier: LoadLibrary, GetVerifierVersion must be 117964801 (0x07080001), then CreateVerifier.
   2. UpdateParameters: Collision, Target, HolderCollision and InitialStock tolerances; MarkCollidingElementsOnly = true; ToolVisibility false.
   3. StartAutoRefine(1000) when quality is adaptive.
   4. UpdatePrecision (below), then CanSetStock.
   5. **SetMesh(stock mesh)**: the stock comes from MachSim as a mesh, so Mastercam does not call SetStockCube.
   6. Per move: SetOperation, MoveID, RapidMode, then BufferedCut / BufferedCircularSweepCut / BufferedThreadCut; then SimulateBufferedCuts.
   - Arc moves: VerificationHelper l.1205 passes ArcData +48 / +56 / +64 as sweep angle, height change and radius change (EnrichedMove.GetArcDataForVerification).
3. Precision (KinematicTree.UpdatePrecision):
   - nails = (PrecisionIndex·222.22222900390625 + 177.77777099609375) · PrecisionFactor. The defaults are index 5 and factor 1, which gives 1288.89.
   - Precision[DataModel 1] = maxExtent / nails.
   - DataModel 3 uses nails·k·0.5, with k = 1.5 (OptimizeForQuality), 0.5 (OptimizeForSpeed), otherwise 1.
4. DataModel (SimulationStream.SelectEngine) is 1 unless the job is 5-axis or a dexel block. useDexelblock gives 3; Force5Axis and
   UbvsIniParams.ForceDataModel 1 / 2 also select it.
5. Frame<float> is 28 bytes: position as 3 floats, then a quaternion (identity = 1, 0, 0, 0 at +12) (EnrichedMove.ConvertToFrame
   l.215990). mwTPoint3d<float> is 12 bytes.

## 3. The verifier object (vtable slots)

CreateVerifier returns a mwCutSimDecorator (vtable @1809f0740, 307 slots): a recording decorator around mwMachSimVerifier. The
engine itself is Verifier::mwvEngine (vtable @180a01ad0). McamVerification calls the slots by byte offset (slot × 8). The full list is
in work/mw/vt_mwMachSimVerifier.txt.

| slot (+offset) | call |
|---|---|
| 1 / 2 | ForceDataModel(WorkpieceRepresentations) / GetDataModel |
| 3 (+24) / 4 | SetPrecision(float) / GetPrecision |
| 9 (+72) | SetMesh(mwAutoPointer<mwTMesh<float>>, float, P3, P3) |
| 10 | SetStockCylinder |
| 11 (+88) | SetStockCube(P3 lowerLeft, P3 upperRight, P3, P3), points by reference |
| 12 | HasStock |
| 18 (+144) | GetMesh(mwstring *, float) → mwAutoPointer<mwTMesh<float>> (hidden return pointer) |
| 20 | GetOriginalStockMesh |
| 25 (+200) / 26 | SetTool(mwAutoPointer<mwTool const>, int id) / SetTools |
| 34 | SetOperation |
| 51 | SetTarget |
| 60 | SetDeviationOffset |
| 99 / 107 / 109 / 114 | Set{,Holder,Rapid}CollisionTolerance / SetInitialStockTolerance |
| 126 (+1008) | Cut(Frame const &, Frame const &) |
| 134 (+1072) | BufferedCut |
| 135 (+1080) | SimulateBufferedCuts(vector<VerificationResult> &) |
| 141 / 150 | SetToolBehavior / SetRapidMode |
| 153 / 154 | (Buffered)CircularCut(Frame, Frame, P3 center, P3 normal) |
| 155 / 156 (+1248) | (Buffered)CircularSweepCut(Frame start, float sweep, P3 center, P3 normal, float dHeight, float dRadius). The sweep is in **degrees** (oracle: 90 removes a quarter annulus) |
| 175 / 178 / 179 | SimulateMotion / Reset / ResetToInitialStock |
| 181 (+1448) | SetRefineNotifier |
| 243 / 244 | Get{Initial,Current}StockVolume |
| 257 / 259 / 266 (+2128) | Load / SaveSimulation / SerializeCurrentStock(mwstring) |
| 298 / 299 / 300 | Get / SetExperimentalSettings / GetExperimentalMethods |

Layouts:
- **mwAutoPointer<T>** is {+0 autoPtrData *, +8 T *}. autoPtrData is 64 bytes: +0 int count, +4 bool owner, +0x20 int lock
  (mwsimstreammanager misc.mwAutoPointer<cadcam::mwEndMill>.{ctor}).
- **mwTMesh<float>**: +8 units. Virtual +104 returns the point vector (mwTPoint3d<float>, 12 bytes); virtual +120 returns the triangle
  vector (mwTTriangle, 24 bytes: 3 point indices, then 3 more ints); virtual +16 on the object at +56 returns the bounding box
  (Meshf.cs).

## 4. Key classes

**Stock models** (RTTI, all in Verifier::):

| DataModel | class | what it is |
|---|---|---|
| 1 (default, 3-axis) | mwvFieldWorkpiece | a 2-D field of nails (mwvTField2d over mwvTDimensionalContainer2d, mwFieldCoordinateScaling, interleaved rows) |
| 3 (dexel block / 5-axis) | mwvExtFieldWorkpiece | |
| turning | mwvRotationalField | |
| other | mwvHeightField2d, mwvListSurface | |

mwvFieldWorkpiece:
- vtable @180a73ce8, 42 slots, 0x180 bytes;
- default constructor @1803e7630, created by @180430db0; the grid is set later from SetStockCube / SetMesh (not decoded yet);
- slot 22 (@18025e010) is the current volume;
- slots 17 to 21 (@1803e8ad0, @1803e91f0, @1803e8fc0, @1803e95c0, @1803e9ac0) are the cut entry points the solid intersectors call.

The decoded part of a nail field (from the cut kernel, section 5):

| offset | field |
|---|---|
| +0 / +4 | nail counts nx / ny |
| +0x10 / +0x14 | spacing dx / dy |
| +0x18 / +0x1c | 1 / dx, 1 / dy |
| +0x20 / +0x24 | origin x0 / y0 |
| +0x38 → +0x28 | the nail array |

- Each nail is 0x2c bytes: +0 the height (float); +4 an id, set to -NaN when cut; +8 / +0xc / +0x10 the surface normal (ny, nx,
  max(nz, 1e-5)).
- Row index = a · i + b (+0x58 / +0x5c: the interleaving); nail = row · stride(+0xc) + j.

**Cutting** is done by solid intersectors (mwvSolidIntersector @180aaf008, purely virtual):

| intersector | vtable | slot 4 / slot 5 |
|---|---|---|
| mwvSolidCylinderIntersector (flat end) | @180a99110 | @1804df2e0 / @1804df380 |
| mwvSolidBallIntersector | @180a99040 | @1804c90f0 / @1804c9190 |
| mwvSolidTorusIntersector (bull) | @180a99848 | @1804f7130 |
| mwvSolidIntersectorOneSide | @180a97eb0 | |

Other cutting classes:
- the sweepers (Cylinder, HalfSphere, Cone, RingSurface, CylinderSurface, ProfileFiller, TwoView), with mwvToolPartContourToSISweepers turning the tool profile into intersectors;
- the tool traces: mwvLinearToolTrace, GeneralLinear, Helix, SweepHelix, TwoPointHelix, Thread, GrindingThread, RevolvedLinear (ToolTraceUtil::Creator::CreateFromMove);
- the moves: VerifierUtil::mwLinearMove, mwCircularSweepMove.

**Tools** are built by the caller:
- mwverifier has only mwTool, mwGenericTool and mwGenericExtrudedTool, with visitors.
- Mastercam builds cadcam::mwEndMill / mwSpherMill / mwBullMill / mwDrill / mwRevolvedTool / mwTypedRevolvedTool in machsim.dll:

| constructor | address |
|---|---|
| mwEndMill(this, double *dia, mwHolderDefinition *, double *, double *, mwArborDefinition *, Units) | @18040edb0 |
| mwSpherMill (same arguments) | @180480130 |
| mwBullMill (the same plus double *corner radius before Units) | @180377020 |
| mwHolderDefinition<double>(Units) | @180372a30 |
| mwArborDefinition<double>(Units) | @18047d500 |

- The holder and arbor constructors share a profile base @180372da0. @180372a00 and @180435360 are copy constructors.
- All the mills build an mwTypedRevolvedTool @180436070, which checks the diameter and length > 1e-12 (error codes 0x889 / 0x88a / 0x88b).
- Units: 1 metric, 2 inch.
- The holder from Mastercam's profile is "UBVS::SetHolderFromProfile".

**Collision** uses SOLID (DT_* exported from mwverifier) for holder and tool, and mwmsimcollisionchecker for the machine.
**Compare**: mwvWorkpieceComparer, mwvTargetComparisonHandler (CalcDistance, CalculateDeviations, GetGougeReport) and mwvGEDistanceProxy.
**Display**:
- the stock mesh comes from triangulators (ExtTriangulatorMarchingSegments, ROAM patches, NailNeighbourTriangulator, OpenMesh decimation);
- drawing is done by mwvHeightFieldRenderer(Optimized) and mwvExtFieldRenderManager (OpenGL inside mwverifier);
- the machine display is in mwcncsimvisualization.

**Licence**:
- mwverifier calls mwSupport!CheckLicense (at mwverifier+0x1800216fe, arguments 0x22, 0, 0x43).
- mwsupport's DllMain reads an embedded resource (FindResourceExW); mwsupport.dat sits beside it.
- Under the oracle it runs as shipped and passes. Nothing is patched, emulated or answered (LIC-1 / tpif precedent).

## 5. The cut, as far as decoded (flat end mill, linear move, DataModel 1)

perf samples of 200 linear cuts (tools/peloader `--mwv`; work/mw/v_hot.c):
- 57 % of the time is in @1804d23c0 (the nail update);
- 14 % in @1802fc5f0 (reached from mwvFieldWorkpiece slots 17 to 21);
- the rest in @1804dd9d8, @1803eac40 (field slot 8) and @1803ec900.

The flat-mill path:
mwvSolidCylinderIntersector slot 4 @1804df2e0 (it picks one of 8 variants by three flags) → @1804d2940 → @1804d3940 (direction
x == 0) / @1804d3be0 / @1804d3160 → @1804dd890 → @1804d23c0.

- **@1804dd890** sweeps the tool's bottom disk along the move:
  1. Columns i = ceil((cx − r − x0)·(1/dx)) … floor((cx + r − x0)·(1/dx)), clamped to [0, nx − 1].
  2. Per column, the half-chord h = sqrt(r² − (x_i − cx)²) gives the rows j between the chord ends at the start and end y, clamped.
  3. The height is interpolated linearly along the move (slope = dz / dy).
  4. A normal is computed for the ramp.
- **@1804d23c0**: if the new height is below the nail's, it calls the change listener (+0x60 vtable[0]), stores the height, sets the
  id to −NaN, marks the nail (@1804d2330, @1802fab40) and stores the normal.

So the default 3-axis stock is a single height per nail (a Z height field). This agrees with Mastercam's precision rule
(maxExtent / nails).

## 6. The oracle (`peloader --mwv`, tools/peloader/mwv_oracle.c; README there)

It runs mwverifier.dll + mwsupport.dll with the real VC2013 CRT, all DllMains, and machsim.dll for the tools. Each case line calls one
slot: DATAMODEL / PRECISION / CUBE / TOOL / CUT / BCUT / ARC / BARC / SIM / VOLUME / MESH (with an STL). Measured on a 100×50×20 box,
with a cut 5 deep and 60 long from (20,25) to (80,25):

| case | native removal | analytic |
|---|---|---|
| flat Ø10, precision 0.5 / 0.25 / 0.1 / 0.05 | 3546.3 / 3467.8 / 3392.0 / 3392.67 | 3392.70 |
| ball Ø10 (buffered, SIM), precision 0.05 | 2615.84 | 2617.99 |
| bull Ø10 r2, precision 0.05 | 3264.98 | 3265.13 |
| flat Ø10, 90° arc, R20, precision 0.05 | 1963.14 | 1963.50 |

- The initial stock volume is the box + p²·height, one extra nail cell (100005 at p = 0.5, 100000.047 at p = 0.05).
- GetMesh of the uncut box is 8 points / 12 triangles. After the flat cut at 0.25 it is 202 / 400, with mesh volume 96531.67 against
  the engine's 96533.44.
- ~2 s per case. 200 cuts at 0.05 take 1.2 s CPU (one OpenMP thread).

Not done yet:
- SetMesh as the stock (Mastercam's own path, section 2);
- a raw nail dump (Verifier::mwRawNailAccess::PutAllNailsToBuffer exists; its layout is not decoded);
- tool axes other than +Z.

## 7. Size of the job and proposed order

Engine proper, excluding boost, OpenMesh, Wm5, qhull and the std templates. These are guesses from the RTTI namespaces (Verifier 315
classes, cadcam 298) and the function counts:

| # | subsystem | DLL / classes | est. functions | needed for |
|---|---|---|---|---|
| 1 | nail field + SetStockCube / SetMesh initialisation + volume | mwvFieldWorkpiece, mwvTField2d, scaling | 300-500 | everything |
| 2 | tool profile → intersectors; linear cut flat / ball / bull | mwTypedRevolvedTool (machsim), Solid{Cylinder,Ball,Torus}Intersector, sweepers | 600-900 | first visible result |
| 3 | arcs / helix / circular sweep | Helix / SweepHelix tool traces | 200-300 | real toolpaths |
| 4 | stock mesh for display (height field → triangles, colours by op / tool) | HeightFieldRenderer, triangulators | 500-800 | replacing verify.c's mesher |
| 5 | holder / rapid collision | SOLID DT_*, collision tolerances | 400-700 | collision report |
| 6 | Compare (target deviation, gouge report) | mwvWorkpieceComparer, TargetComparisonHandler | 300-500 | Compare tab |
| 7 | DataModel 3 dexel block / 5-axis; turning (rotational field) | mwvExtFieldWorkpiece, mwvRotationalField | 1500+ | 5-axis, lathe Verify |
| 8 | machine model / display | mwcncsim, mwcncsimvisualization, mwmsimcollisionchecker | 20,000+ | probably never (our Qt / GL display stays) |

The order is 1 → 2 (flat, then ball, then bull) → 3 → 4 → 6 → 5 → 7. Each step is checked against the oracle: volumes now, and a
nail dump once mwRawNailAccess is decoded.

## 8. Why the port has not started, and the next steps

The cut kernel is decoded (section 5). The grid set-up is not. SetStockCube calls engine virtual +0xe8 with a box object
(@18018ad70), and the field's nx / ny / dx / origin are filled somewhere below that. Without it the port would have to guess the nail
spacing and placement, which the no-improvisation rule forbids. Next steps:
1. Decode SetStockCube → +0xe8 → the stock creation → the field's Init (where the grid comes from the precision), and slot 22 (the volume).
2. Decode mwRawNailAccess and add a `NAILS file` command to the oracle, for comparison nail by nail.
3. Port 1 and 2 into viewer/mw_field.c and viewer/mw_cut.c, behind `MCAM_MW_ENGINE=1` (off by default), with a minimal hook in verify.c.
   Then compare against the oracle, then run regress_par and postreg.

## 9. The nail field set-up (decoded 2026-12-19, branch mw-engine-2) and the port

Found with gdb on the oracle (hardware watchpoints on the field and on nail 0; a one-level-per-cut unwind through .pdata), then
read in the decompile (~/mastercam-re/work/mw/v_grid.c, v_geo.c, v_init.c, v_mesh.c, v_cut.c).

Stock creation:
- SetStockCube builds mwvInitStockCube (@18018ad70, corners ordered min / max).
- SetMesh builds mwvInitStockMesh (@18018b0f0). Its box is the mesh's cached box: min / max over every triangle's corners from ±3e38
  (@180601cc0 → @180601350). Mastercam passes tolerance 3e38, which means the engine default (engine settings +0xd0).
- Both go to Workpiece::Initialize @18011b650(stock, ?, constraint box, precision, extra box). With the constraint and extra boxes at
  their ±3e38 defaults, it does three things:
  1. Init (slot 8) with the stock box and the engine precision;
  2. AddVolume (slot 10, @1803e7db0), which runs mwvFieldWorkpiece::GeoDispatcher (vtable @180a73e40) on the stock;
  3. stores the volume (slot 22) as the initial volume (+0x18).

**Init** (mwvFieldWorkpiece slot 8, @1803eac40):
- L = box max − min per axis, in float.
- n = floor(L / precision) + 1, at least 2; above 2^31 it throws "Impossible to create: n nails" (@1801bc890). ny is computed first, then nx.
- spacing = L / (n − 1); origin = the box corner; z0 = box zmin.
- The grid record is copied into the field by @180430b50. The field is at workpiece +0x138: +0 nx, +4 dx, +8 lx, +0xc x0, +0x10 ny,
  +0x14 dy, +0x18 ly, +0x1c y0, +0x20 z0, +0x28 the nail vector.
- Nail index = iy·nx + ix (@180430b40).
- Every nail starts as height 0xcf000000 (−2^31, empty), id −1, normal (0, 0, 1), then +0x14 0, +0x18 −1, +0x1c u16 0x100, +0x1e 0,
  +0x20 −1, +0x24 0.
- Then the 10×10 volume blocks are set up (@18025e040).

**Fill:**
- A cube equal to the field's box (GeoDispatcher slot 4, @1803ecb50; any other cube throws "Add cube for a cube smaller than world
  not implemented") sets every nail to the z length (@1803ec900).
- A mesh goes to GeoDispatcher slot 2 (@1803ecd50). If @18011a4c0 finds a box ("Box stock detected!": exactly 12 triangles, every
  point within squared distance 1e-4 of one of the 8 box corners, all 8 used), it is turned into the cube of its box. Otherwise the
  mesh is rasterized (@1805a7690 / @1805a5c50, not ported).
- Revolved and offset meshes throw "not implemented" in this model (slots 0 / 1).

**Volume** (slot 22, @18025e010 → @18025d500 / @18025dc00):
- Per 10×10 block: Σ height, x outer and y inner, with nails on the border (ix 0 or nx − 1, iy 0 or ny − 1) counted half. A corner is
  also half, which is the +p²·h seen in section 6.
- Block value = (dx·Σ)·dy. Blocks are kept per dirty region and summed in order.
- Empty nails (−2^31) are summed as they are.

**Port:** viewer/mw_field.c and mw_field.h (Init, cube fill, box-mesh test, volume, the nail dump). It is not linked into the app yet,
so Verify is unchanged; MCAM_MW_ENGINE=1 is the switch, read by mw_engine_enabled() for the coming verify.c hook.
tools/tests/mw_field_oracle.sh compares it with `peloader --mwv` on 5 cubes (precision 0.05 to 0.7, negative and non-multiple
sizes, a 0.5-wide sliver) and 2 SetMesh boxes. The result is **7 of 7 identical**: grid header, all 284,405 nails field by field, and
both volumes to 9 digits.

Oracle findings:
- REMESH (GetMesh fed back to SetMesh) is not a box: GetMesh of the uncut box at tolerance 0.01 has 10 points and 14 triangles. The
  rasterizer then leaves the x = xmax column empty, and the volume comes out at −1.4e10. So a stock given as a mesh only fills
  correctly through the box test, or once the rasterizer is ported.

**The cut chain** (flat end mill, linear move, DataModel 1), from the gdb unwind:
1. @1800fb5b0, mwvMoveIntersection::IntersectLinearMove_DispatchSolid, and the stock dispatch IntersectMove_Revolved (@1800fe7a0).
2. @180104a00, then @1800ff580 ("MillingRevolved_3axisModel"): it builds a mwvRevolvedLinearToolTrace and looks up the tool's
   cached intersector set (@180269ec0, @180329060).
3. @1804c18f0 loops over the intersectors (the vector at +0x28) and calls slot 1 of each.
4. mwvSolidIntersector slot 1 (@1805bf440) → @1805bf950. That swaps x and y when the move is not mainly along y
   (|dx/dy| > 0.01, or |dy| ≤ 1e-6), stores the segment, then calls slot 4.
5. mwvSolidCylinderIntersector slot 4 (@1804df2e0) picks one of 8 variants by 3 flags (swap, a tool flag at +0x5c, a caller flag).
6. Each variant (@1804d2840 … @1804d2f40) runs one of three kernels by the segment's parameters:
   - @1804d3940 → @1804dd890, the bottom disk swept along the move;
   - @1804d3be0 → @1804d6c90;
   - @1804d3160 → @1804da7e0.
   It then stamps the end disk (@1804df6c0, @1804dfab0, @1804e0270) unless the move goes down.
7. @1804d23c0 lowers each nail (section 5).

Not ported yet:
- the intersector parameters (the segment record +0x18 … +0x80 and the intersector's +0x5b0 / +0x5b4 radius terms);
- the end disk;
- the ramp kernels.
These are the next step, with the oracle's NAILS dump after each CUT.

## 10. The flat end mill's linear cut: decoded and ported (2026-12-19, branch mw-engine-3)

viewer/mw_cut.c / mw_cut.h port mwvSolidCylinderIntersector (vtable @180a99110) for the tool axis +Z. Every function and its
address are cited in the code. tools/tests/mw_cut_oracle.sh runs the oracle and the port (tools/tests/mw_field_cli.c: TOOL END,
CUT, MOVEID) and compares the NAILS dump nail by nail after the moves of each case. Result: **23 of 23 identical**:
- X, −X and Y moves; a plunge; a ramp along X;
- diagonals, flat and ramped, up and down;
- moves within 0.01 of the Y axis;
- a move that leaves the stock; cuts below the stock bottom and through it;
- chains of consecutive moves;
- two precisions;
- two seeded chains of 40 random moves.

Each case checks height, normal, move word, mark byte and volume, and the CUT result. The random chains compare everything except
the move word and the CUT result; see "Move numbers" below.

**Slot 1 @1805bf440 (mwvSolidIntersector), per move:**
- Previous-move state:
  - the last end point (+0x4fc..+0x504; +0x4f9 = one is set);
  - "a move is pending" (+0x4f8);
  - "the last move did not go up" (+0x5e0).
- A move that does not start where the last one ended first stamps the last one's end disk (@1805bed10 → slot 5 @1804df380).
- The move's ids (param_4: move number, tool index, two mark bytes) go to +0x5d4, and the previous ones to +0x5c8.
  - The kernels write with +0x5d4 (@1805bf3a0).
  - The variant's own disk stamp runs after @1805bf3f0, so it writes with +0x5c8.
- The z of the move is first moved by −z0 of the workpiece (@1800ff580: @18011b590 +0x5c, @180251440), then +0x5c4 is added
  (0 in all oracle runs).

**View @1805bf950:**
- The x / y swap applies unless the move is mainly along y.
- Vtable slot 8 (+0x40) is an empty `ret` (@1803d7040).
- The segment record @1805beb40 (rec = intersector +0x508, floats):

| index | value |
|---|---|
| [0..5] | a0 b0 z0 a1 b1 z1 |
| [6..8] | d |
| [0xe] / [0xf] | r / r² |
| [0x12] | \|d\| |
| [0x13..0x15] | d / \|d\| |
| [0x16..0x18] | d_xy, \|d_xy\| |
| [0x19] / [0x1a] | the unit xy direction |
| [0x1b] | dz / \|d_xy\| |
| [0x1c] / [0x1d] | dz / \|d\|, \|d_xy\| / \|d\| |
| [0x1f] | byte: [0x1b] ≥ 0 |
| [0x20..0x22] | (−[0x1c]·[0x19], −[0x1c]·[0x1a], [0x1d]) |
| +0x28 / +0x30 | pointers to the higher / lower end |

**Variant (slot 4 @1804df2e0)** @1804d2940 (swap view, intersector +0x200) or @1804d2d40 (no swap, +0x168), for the Verifier's
Cut (tool flag +0x5c set, caller flag 0):
- rec[0x18] = 0 (vertical move): no kernel.
- d_a = 0: @1804d3940 / @1804d3b00 → @1804dd890 / @1804de960. This is the disk swept along b. The two are identical except for the
  nail write @1804d23c0 / @1804d2600.
- dz = 0: @1804d3be0 / @1804d4220 → @1804d6c90 / @1804d8f50. This fills a parallelogram:
  - four mwvBordersLineSegment @1805c0b40;
  - slot 0 @1805c0d20, slot 1 @1805c0d70 with @1803778c0;
  - the plane @1805c0e70;
  - rows @1804d4a40 / @1804d6250.
  The second interval those helpers return is always empty, so the hole branches never run.
- Otherwise: @1804d3160 / @1804d35e0 → @1804da7e0 / @1804dc3d0, the inclined disk:
  - the band mwvBordersLineSegments @1805bfbf0 (slots @1805bfc60 / @1805bfcf0);
  - two mwvBordersHalfSphere @1805c08a0 (slots @1805c08f0 / @1805c0980) with the same direction, negated when the move goes
    down;
  - the lower end's half-disk complemented (@1804c9370 with @1804c9000 / @180371bd0);
  - the interval-with-hole intersection transcribed from @1804dad1e;
  - the b range @1804c4ed0;
  - rows @1805c0ac0 + @1804d4540 / @1804d5d50, normal @1804df1d0.
- After the kernel, @1805bf3f0. If dz ≥ 0 and (the last move did not go up, or nothing is pending), the start disk is stamped:
  - @1804df6c0 / @1804dfe90;
  - borders mwvBordersSphere @1805bfdb0 (slots @1805bfdf0 / @1805bfe50);
  - rows @1804d4850 / @1804d6060, normal (0, 0, 1).
- Nail write (@1804d23c0 and the row functions): only when the new z is below the nail.
  - It then sets id −1.
  - It writes the move word +0x14 and the mark byte +0x1c (@1804d2330).
  - It marks the block dirty (@1802fab40).
  - Normal: +8 = x, +0xc = y in both views; nz at least 1e-5.

Float order is the disassembly's. Ghidra hoists sub-expressions: in @1804dd890 z = k·db·m + ((j0·db + ob − bs)·m + zs), and the
normal uses t·(|s|·m). The files are built with -ffp-contract=off (viewer/Makefile, viewer-qt/CMakeLists.txt).

**Not ported; heights and normals are not affected (argued from the code; the oracle runs agree):**
- The block clip @1802f9c30 → @1802f9310. It narrows a disk stamp's or ramp's rows to the 16×16-nail blocks whose cached maximum
  (@1802fc5f0) is above the move's lowest z. A block it drops holds only nails at or below every height the stamp would write.
  - Exception: a block whose maximum is ≤ 0 is also dropped. That can matter for a ramp or disk below the stock bottom over a
    partly cut block. The below-bottom oracle cases are identical.
- The early exit at the top of slot 1 (@1805beff0 / @1805beea0 over the same block grid): the move is above every nail it could
  reach.
- **Move numbers.** The nail's move word is the engine's move-history index (FUN_180269b60 from @1800ff580), not SetMoveID
  (slot 83, added to the oracle as MOVEID: no effect on the word).
  - A move whose trace box misses the stock gets no number.
  - A vertical retract gets a number but never reaches slot 1.
  - The port takes the ids from its caller. The random chains therefore compare without the move word.

**Order of stamps matters for normals.** Calling slot 2 (@1805beda0) after every move gives the same heights. A tied nail can
then keep another kernel's normal (oracle cases end_thru, end_rnd7). verify.c therefore does not flush. It reads what slot 2 would
stamp through mw_cyl_peek (stamp, read, restore).

**verify.c hook (MCAM_MW_ENGINE=1, off by default).** vf_cut sends a line or rapid with these properties to mw_cut:
- Top plane, or a frame that keeps Z (fr_w);
- a flat end mill (VfTool zsurf all 0);
- no shoulder / shank / holder stamps;
- a box stock.

Everything else stays on our engine. The bridge is OURS until the display mesh is ported (MW-3):
- The field is the stock box at the grid's pitch.
- Each column is lowered to the nail nearest its centre, through col_sub with the cut key; a rapid uses the collision key and
  sets VFE_FLUTE.
- vf_restore / vf_reset / vf_set_initial start a new field; the columns keep the cuts.

With the switch off, nothing changes (verify_test OK). With it on, verify_test fails one case: "plunge right through"
1556.25 for 1570.80 ± 10. That is the nearest-nail sampling of a disk at the grid pitch. The oracle at precision 0.5 is +0.9% off
the analytic volume as well.

Ball (mwvSolidBallIntersector @180a99040) has the same slot-4 dispatch by view / caller flag. In addition it keeps four
hemisphere masks (+0x5e8..+0x600, set to 0x101 per move) that choose which half of the sphere the end stamps apply
(@1804ca770 and the others; slot 5 @1804c9190). Not decoded yet.
Ball call paths (gdb on the oracle, end-mill-sized ball D10, precision 0.5):
- X, ramp along X: slot 4 → @1804c5150 (swap view) → @1804c6330.
- Diagonal, flat or ramped: @1804c5150 → @1804c5a70.
- Plunge: no kernel.
- Every case then runs the sphere stamp @1804c9b80; slot 5 @1804c9190 → @1804c8aa0 → @1804c9b80 runs it again at the end.

**Verify precision (decoded 2026-12-19, mw-engine-4).** mwsimstreammanager KinematicTree.UpdatePrecision, applied by VerificationHelper.UpdatePrecision as
the verifier's Precision. In C, mw_precision (viewer/mw_field.c):
- nails = (float)((double)(float)PrecisionIndex · 222.22222900390625 + 177.77777099609375), then nails = (float)((double)nails ·
  PrecisionFactor).
- Precision[1] = (float)(MaxExtent / nails). MaxExtent = max(DeltaX, DeltaY, DeltaZ) of the stock mesh's bounding box (mwentities
  ModuleWorks.BoundingBoxf).
- Defaults: PrecisionIndex 5 and PrecisionFactor 1 (SimulationSettings, the greyed slider).
- Index 10 waits for the stock's PrecisionAdjustmentFactor; above 1 it switches to DataModel 3. Not handled.
- The verify.c hook now uses this precision instead of the grid's pitch. With MCAM_MW_ENGINE=1, verify_test passes all cases
  ("plunge right through" 1568.75 for 1570.80).

### 10.x Ball end mill linear cut (decoded 2026-12-19, mw-engine-4; viewer/mw_cut.c MW_BALL)

mwvSolidBallIntersector (vtable @180a99040) shares slot 1 @1805bf440 with the cylinder.

**Ball slots.**

| Slot | Function | What it does |
| --- | --- | --- |
| 8 | @1804c90c0 | Called by the view setup @1805bf950 on copies of the points: z + R, so the record holds the sphere's centre. |
| 4 | @1804c90f0 | Picks the variant: @1804c5150 (swap) / @1804c55d0 (no swap), and the others by flag. |
| 5 | @1804c9190 | Stamps the end sphere (@1804c8aa0, this +0x514), then resets all 4 masks. |
| 6 | @1804c9500 | Resets all masks. Called only from slot 1's early exit (not ported). |
| 7 | @1804c9290 | On a view change, resets the mask B[1 - cur]. |

**Masks.** There are four row masks: +0x5e8 A0, +0x5f0 A1, +0x5f8 B0, +0x600 B1. Each is open lo / hi bytes, then rows of b intervals
{lo, hi, hole lo, hole hi}, then +0x10 count and +0x14 first row. +0x5e0 = cur.

**The variant** @1804c5150 runs in this order:
1. @1805bf3a0.
2. Depending on the record:
   - rec +0x60 == 0 (vertical): A[cur] / B[cur] are set empty or open by the sign of dz.
   - rec +0x18 == 0 (along b): @1804c6330 → @1804cff90 sweeps the ball along b and writes A[cur] / B[cur].
   - Otherwise: @1804c5a70 → @1804ccc90.
3. @1805bf3f0.
4. The sphere stamp @1804c9b80 at the start, without B[1 - cur] (the previous move's end mask) and A[cur]. The rows are
   @1804c6df0, and @1805bfe50 when a row is open.
5. cur = 1 - cur.

**@1804ccc90** (any other direction):
- mwvBordersLineSegments @1805bfbf0, the band.
- Two mwvBordersHalfEllipse @1805bff20 (vtable @180aaf1b0; slots @1805c0240 / @1805c03f0 / @1805c07d0 / @1805c0800):
  - the great circle across the move, projected; its half-axes are R and |sn| R;
  - when level it is a line: @1805c0750. Otherwise @1805c0560 with @1805c01d0 / @1805c0080;
  - filled into A[cur] (start, flag 1) and B[cur] (end, flag 0) by @1804c8d40.
- The column range @1804c4ed0.
- The rows of the swept cylinder @1804c6a40 within band ∧ A ∧ B.

**Port.** Not ported, as for the cylinder: the block clip @1802f9c30 and slot 1's early exit (with the ball's slot 6 mask reset).

**Results.**
- tools/tests/mw_cut_oracle.sh: 42 of 42 identical (19 flat, 23 ball). Each case is compared after the moves and again after
  VOLUME (the end stamp).
- The verify.c hook takes a ball when the decoded profile is a sphere of radius rmax, within tp_polyline's chord 0.02. That test
  is ours; mcverify's tool conversion is not decoded.
- Known difference: mw_field_volume (the CLI's VOLUME) can differ from the engine's "current" by about 0.003 % on some stocks
  (CUBE -5 -3 -10 45 27 0 at 0.2), with every nail identical. The engine probably adds up the removed volume through the
  change listener (+0x60, called by every stamp). Not on the Verify path.

### 10.y Bull end mill (mwvSolidTorusIntersector, vtable @180a99848): the map (decode next)

**Slots.**
- 0 @1804f7070.
- 1 @1805bf440 (shared).
- 2 @1805beda0.
- 3 @1803d7040 (empty).
- 4 @1804f7130: the variants, as the ball's, by (caller flag, swap, tool flag):
  - +0x200 → @1804e0540 (swap);
  - +0x168 → @1804e0940;
  - +0xd0 → e0740, +0x38 → e0b40, +0x3c8 → e0840, +0x298 → e0a40, +0x460 → e0440, +0x330 → e0640.
- 5 @1804f71d0: the end stamp by swap / flags:
  - f1a60 (+0x200), f2ae0 (+0xd0), f3b60 (+0x168), f4be0 (+0x38);
  - with the tool flag: f11f0 (+0x460, +0x514), f22d0 (+0x330), f32f0 (+0x3c8), f43d0 (+0x298);
  - then the 4 masks are reset.
- 6 @1804f73e0: resets the masks.
- 7 @1804f72d0.
- 8 @1804f70a0: z + rc (+0x5b8); the record holds the tube centre's height.

**Fields** (gdb, BULL D10 rc 2):
- +0x5b0 R, +0x5b4 R²;
- +0x5b8 rc, +0x5bc rc²;
- +0x5e0 R - rc, +0x5e4 its square;
- +0x5e8 cur;
- masks +0x5f0 / +0x5f8 / +0x600 / +0x608, with 0x18-byte rows initialised by @1804f7430.

**Variant @1804e0540.**
1. @1805bf3a0.
2. Depending on the move:
   - vertical (rec +0x60 == 0): the masks;
   - level (rec +0x20 == 0), along b → @1804ebdb0 (220 lines; flat band |a - ca| < R - rc, torus band to R);
   - level, otherwise → @1804e5400 (552 lines);
   - not level → @1804e13b0 (259 lines).
3. @1805bf3f0.
4. The torus stamp @1804f1a60 (340 lines).
5. cur ^= 1.

Traced SEQ: e0540 ebdb0 f1a60 | e0540 e5400 f1a60 | e0540 e13b0 f1a60 | e0540 f1a60 (plunge). Dump:
~/mastercam-re/work/mw/v_bull.c. Helpers, about 60 functions: f6750 / f5730 / f6210 / f63d0 / f6590 (row solvers), c1b00,
c3ab0, c4060 (borders).

### 10.w Arc moves, flat and ball (decoded 2026-12-19, mw-engine-5; viewer/mw_cut.c mw_cyl_arc)

**Mastercam's call.** VerificationHelper.Cut (mwsimstreammanager l.1187) sends an arc move as BufferedCircularSweepCut (slot 156):
start frame, centre, normal, sweep (degrees), height change, radius change from MoveData.ArcData +0 / +24 / +48 / +56 / +64
(EnrichedMove.GetArcDataForVerification scales the last three by the step's move-id fraction; ArcData +72 is a CW flag).
Where ArcData's normal / sweep sign come from (the sim stream's mwHelixMoveCreator) is not decoded: the hook's convention is ours.
The oracle gives identical nails for -90 about +Z and +90 about -Z (arc_cw / arc_cw_negn).

**The trace.** CircularSweepCut makes a mwvSweepHelixToolTrace (vtable @180a015d8; CreateFromMove @1802500a0). The move
simulation (@1800809d0) linearises it before the intersection: @18024fb90 runs the mwvToolTraceUtilityTraceConverter visitor
(vtable @180a4a660); the sweep helix's accept (slot 5 @1806d1440) calls the converter's slot 1 @180252540:
- tolerance = min(+0x94 / 10, extent · 1e-4): +0x94 the precision, extent = the largest box size of the target (@18011ae20 →
  @18039be60). The converter returns it; it becomes the segment key (below).
- the end frame: the trace's slot 2 @18008e4f0 (normal normalised in double; the start's offset from the centre split into the
  height h along n and the radial part v; end = centre + q(sweep about n)·v·(|v| + dr)/|v| + n·(h + dh); q from @180034d40).
- mwvCircleInterpolation init @180464980 → @180465250: a negative sweep is made positive with the normal negated; q = the
  rotation from +Z to −n̂ (@180032120: axis (−n.y, n.x, 0), angle acos(n.z), times the identity @18003bcc0); both ends taken
  into q's frame (conjugate, @18003be60); r0 / r1 their radii (an end on the axis throws "endpoint on rotation-axis").
  step = 2·acos(1 − tol / max(r0, r1)) (tol 0: 1° · 1); N = max(1, ceil(sweep_rad / step)); (sin, cos) of sweep_rad / N by
  the engine's own sincos @1806ceb50 (cephes SSE, ported bit for bit).
- the steps @180464700: chord i ends at the frame of the start rotated i times (the cos / sin pair kept as a running rotation),
  radius and height interpolated linearly in i / N, back through q; the last chord ends exactly at the end frame.
- each chord is a mwvGeneralLinearToolTrace (@180253bf0 appends it); IntersectMove @1800fb860 → @1800fb680 cuts the chords in
  turn through the same slot 1 as a linear move.
- (mwvTwoPointHelixToolTrace, slot 2 @180253670 / @180464d20, takes start and end instead of the sweep; Mastercam does not use
  it for Verify.)

**One intersector per key.** @1800ff580 gets its intersector from a map (@18032e030, a boost unordered_map; hash @18032dce0).
The key holds the segment's tolerance: 0 for a linear move, the converter's for the chords (gdb: key floats 0 / 0.01). So the
arcs' chords go to a second intersector with its own pending end stamp, previous end and views (gdb: two `this` pointers at
slot 1). The finish (slot 2) runs over the map newest first (oracle cases arc_plunge_end*: with the lines' intersector made
first, the arcs' is finished first, and the other way round). Port: MwCyl.arc, made by mw_cyl_arc; MwCyl.arc_older.

**Not ported:** @180329060, which snaps a trace's end to its start per axis when they differ by ≤ extent · 1e-5 and zeroes
direction components under a tolerance (lines and chords alike; the oracle cases have no such near-equal coordinates).

**Results.** mw_cut_oracle.sh 78/78 nail-identical (36 arc cases, flat and ball: CCW / CW / CW about −Z, full circles, 270°,
helical up and down (720°, −400°), spiral (dr), R 0.4 and 0.02, leaving and outside the stock, the XZ plane, a tilted normal,
the odd stock, a fine field where precision / 10 sets the tolerance, chains with lines, the finish order).

### 10.v Verify's default (MW-6, mw-engine-5)

mw_engine_enabled() is 1 unless MCAM_MW_ENGINE=0. The hook takes a line, rapid or arc in the Top plane, VfTool.mw_kind flat / ball,
no tool part stamp (np = 0: no shoulder / shank / holder check and no part thicker than the cutter), a box stock; everything else
goes to our engine. In the misc scenes no move qualifies (the tools have a thicker arbor / shoulder, or are type 12), so their
Verify results come from our engine. Our engine now steps an arc by its length (a full circle cut only its end; arcs were
under-sampled): misc goldens sim_colorloop / sim_compare / sim_cutcolor / sim_posbar / sim_runmodes / verify_end /
verify_holder_crash / verify_holder_miss / verify_stop_collision / vfopts_cyl re-blessed for that (more volume removed, the
holder collisions on the arcs between the lines found too, so the report rows merge into ranges and vfcoll:1 lands elsewhere).

### 10.z The Simulator's precision setting; the tool conversion (in progress), 2026-12-19, mw-engine-5

**Precision setting.**
- **Where it lives:** VerifySettings.PrecisionIndex is the main window's "PrecisionSlider" (ubvs mainwindow.baml: UBVS.LazySlider,
  LazyValue = PrecisionIndex TwoWay, IsSnapToTickEnabled, IsMoveToPointEnabled, next to PlaybackControlsPrecisionTextBlock).
- **Range:** no Minimum / Maximum are set, so WPF's 0..10 applies.
- **Index 10:** the adaptive mode. OptionsViewModel.SimulationEngineWarningText checks for ≥ 10, and KinematicTree waits for the
  stock's PrecisionAdjustmentFactor.
- **On change:** MainWindowViewModel.PrecisionIndex asks ConfirmSimulationReset and resets the simulation (category flag 8).
- **PrecisionFactor:** no UI; SimulationSettings default 1f, otherwise from the XML-serialised settings.
- **Port:** VF.mw_prec_index / mw_prec_factor (verify.h), defaults 5 / 1, used by the hook. Index 10 is taken as 5 (not handled).
- **UI (mw-engine-6):** the Verify window's Precision slider is live (viewer-qt simwin.cpp prec_, cui_verify.c vf_precision_set):
  0..10 ticks, the value taken on release (LazySlider). A change after the run has started asks ConfirmSimulationReset's
  question (caption "Precision", UbvsResources ConfirmSimulationResetMessage with {0} = "Verify", OK / Cancel, Question icon;
  hook ask_ok_cancel, scripts askok:0/1); OK resets the run (vf_to_start, which drops the MW field so the next move makes it at
  the new index), Cancel puts the old index back. It only changes moves that go through the MW port (np = 0, see 10.aa).

**Tool conversion (machsim.dll, found so far).**
- **The handler:** "UBVS::mwToolHandler::SetToolFromOp" @180199200. It builds a handler object @1801a2c00 (vtable @180ce49f0)
  from the op's tool definition and passes it to the session's slot +0x288.
- **The MW tool:** Tool::CreateTypedTool @1807a8390 builds it from SetTypedToolParams @1807aa530 (6 doubles + a bool). It
  checks Tool +0x50:
  - [0] d;
  - +0x18 f;
  - +0x20 / +0x28 α / β;
  - +0x30 the bool.
- **The choice:**
  - α = β = 0 and f = 0 → mwEndMill @18040edb0;
  - f = d · 0.5 → mwSpherMill @180480130;
  - other f → mwBullMill @180377020;
  - when the bool is set, other constructors (@18037af20 / @180483760 …);
  - α or β ≠ 0 → other shapes.
- **APT:** machsim's APT reader mwCLParserCmdToolDefApt (@1807dfdd0, vtable @180da8be8) feeds SetTypedToolParams from
  CUTTER/d, r, e, f, α, β, h (it doubles d for stream version ≥ 1.2; bool = h ≠ 0).
- **The Simulator's conversion (found, mw-engine-5).** The handler is mcamConvertors::mwToolConvertorFromOp (RTTI of vtable
  @180ce49f0; base mwToolConvertor @180ce49c0, sibling mwToolConvertorFromChain @180ce49d8). Slot 1 @1801a36d0 → @1801a3e40 →
  @180837a90 (TlToolMill true physical length vs the op's +0x298) → **@1808357b0**, which switches on the op tool's type (+4)
  and builds the cadcam tool directly (constructor → class by RTTI of the vtable it stores):
  - 1 center drill (@180378de0), 2..9 the drills / taps / reamer / boring bar / counterbore / countersink constructors;
  - **10 flat end mill: mwEndMill (@18040ed20) when TlToolEndmill.ChamferLength = 0, else mwReamer (@18047fa50, chamfer / (d/2))**;
  - **11 ball: mwSpherMill (@1804800a0)**;
  - 12 chamfer mill: mwChamferMill (@180377600; corner value +0x3f8, at least 1e-10);
  - 14 slot mill: mwSlotMill (@18037af20); 18 lollipop: mwLolMill (@180483760);
  - **19 bull: mwBullMill (@180376f90)**; 25 barrel (profile radius / barrel length).
  The managed side passes it on unchanged: mwubvsproxy MachsimObjectBVListenerSimulationStream.SetTool(toolInfo, toolPtr) →
  SimulationStream.SetTool → CreateOrReuseTool (aTool) → VerificationHelper → McamVerification.SetTool (slot +200).
  So a flat end mill with a taper angle is still an mwEndMill (a cylinder), and a corner-radius / chamfer shape only counts by type.
- **Port:** VfTool.mw_kind (vf_tool): type 10 without chamfer → MW_FLAT, 11 → MW_BALL, else our engine. It replaces the
  profile test.

### 10.aa The tool's parts: what Mastercam passes (decoded 2026-12-19, mw-engine-6; port not started)

**Behaviour per part** (ubvs McamSimStreamParameterAdapter.GetToolbehaviour; VerificationHelper.UpdateToolbehaviour sets
McamVerification.ToolBehavior when it differs; McamVerification.SetToolBehavior packs it into VerifierUtil::mwvToolBehavior and
calls mwMachSimVerifier slot 141 (+1128, mwCutSimDecorator::SetToolBehavior @18001df80, (const mwvToolBehavior &, bool = 0))).
- mwvToolBehavior = 4 × mwvToolElementBehavior of 7 bytes, in the order Flute (+0), Shaft (+7), Arbor (+14), Holder (+21).
- mwvToolElementBehavior bytes (mwentities VerifierToolElementBehavior(removesMaterial, isCollisionChecked,
  rapidCollisionReportSuppressed, simulateHoles, simulateThicknessInTurning, isSafetyDistanceChecked)): +0 RemovesMaterial,
  +1 IsCollisionChecked, +2 RapidCollisionReportSuppressed, +3 SimulateHoles, +4 SimulateThicknessInTurning,
  +5 IsSafetyDistanceChecked, +6 0.
- Mill tool (not lathe):
  - Flute (TurningFlute…): (TurningFluteCut, false, !TurningFluteCollCheck, SimulateHolesInTool, false, false);
  - Shaft (TurningShaft…): (TurningShaftCut, TurningShaftCollCheck, !TurningShaftCollCheck, holes, false, false);
  - Arbor (TurningArbor…): (TurningArborCut, TurningArborCollCheck, !TurningArborCollCheck, holes, false, false);
  - Holder (TurningHolder…): (TurningHolderCut, TurningHolderCollCheck, !TurningHolderCollCheck, holes, true, false).
- Lathe tool: Flute (LatheFluteCut, false, !LatheFluteCollCheck, holes, false, false); Holder = Shaft = Arbor = (LatheHolderCut,
  LatheHolderCollCheck, !LatheHolderCollCheck, holes, true, false).
- SimulationSettings.SetDefaults (l.775-833): every *Cut = true; TurningHolderCollCheck / TurningFluteCollCheck /
  LatheHolderCollCheck / LatheFluteCollCheck = true, TurningArborCollCheck / TurningShaftCollCheck = false. So by default every
  part removes material, and the holder is also collision-checked. (The "Cut" settings have no UI in our Verify window yet.)
- Our names: CollMillShoulder = TurningShaftCollCheck, CollMillShank = TurningArborCollCheck (cui_verify.c l.856).

**The parts on the cadcam tool** (machsim.dll, Ghidra ghidra_machsim; dumps ~/mastercam-re/work/mw/ms_parts.c):
- @1808357b0 case 10 builds the shaft with @180435e40(this, &shoulder diameter, &length, &units): vtable @180d3c920, +0x10
  diameter, +0x18 length (each must be > 1e-12, errors 0x889 / 0x88a); wrapped in an mwAutoPointer by @180835210.
- The revolved tool @180435f50 (called by the mwEndMill constructor @18040ed20) copies that shaft into +0x68 (diameter +0x78,
  length +0x80) and checks the shaft length lies within [+0x58 - 1e-12, +0x60 + 1e-12] (error 0x88b).
- The holder (@180837a90): an mwHolderDefinition (vtable @180d21758) from @1803fa880, filled by @18083cca0(holder, flag,
  length, 0) from the op's holder (TlToolMill GetTruePhysicalLength minus the op's +0x298 when > 0). @18083cca0 copies the
  holder's profile (a 2D contour, @1803c3dc0 / @1803c6930) and transforms it by @18083ce80(flag, length).
- The arbor definition (@18084a2f0) is built from the op tool too (@18040f0d0, @18084a820, @1803fabb0).

**How mwverifier makes intersectors from a part** (mwvToolPartContourToSISweepers<OneSide / TwoSides>; the SweeperCreator
visitor vtable @180a9d848: slot 1 @18054aca0, slot 4 @18054ba80 (arc segment), slot 5 @18054bf90 (line segment), slot 7
@18054ab70): the part's 2D profile (r, z) is walked segment by segment and each becomes a sweeper (cylinder for vertical lines,
cone, ring / half-sphere for arcs, @18053baa0 creates one, @18033dc50 adds it to the set; consecutive sweepers are told whether
they meet (|Δ|² > 1e-24) through slot 5 / 6). Dumps: ~/mastercam-re/work/mw/v_sweep.c. Not decoded further yet.

**Next:** the oracle's TOOL command gains a shoulder / shank / holder (the shaft via @180435e40; the holder profile via
mwHolderDefinition), SetToolBehavior (slot 141) as Mastercam sets it, then nail-by-nail cases (shoulder below the stock top,
holder touching), then the port of the sweepers (cone, ring, the shaft cylinder above the flute) and the hook for np > 0.


### 10.ab Tool parts in the oracle; the trace snap; parts above the stock (2026-12-19, mw-engine-7)

**Oracle.** `TOOLS END|BALL dia len flute shoulder_dia shoulder_len` builds the tool as machsim @1808357b0 case 10 / 11 does: the
shaft @180435e40 (shoulder diameter, length = TlToolMill GetCuttingDepth + 1e-7), then mwEndMill @18040ed20 / mwSpherMill
@1804800a0 → @180435f50 (+0x50 dia, +0x58 flute = op tool +0x290, +0x60 len = max(op tool +0x2a0, the shaft length), shaft at
+0x68; the shaft length must lie in [flute, len]). `BEHAV` sets slot 141. `CUTSIMLOG` sets bytes +0x1d2 / +0xa46 of the settings
block @1800dbda0, and the factory then logs what it builds (mwverifier's logger @180030770; under gdb, break there and read the
wide string in rdx).

**What the engine does with the parts** (oracle, DataModel 1, a flat end mill 10, flute 5, shoulder 14 × 10, len 50):
- With no SetToolBehavior, only the flute removes material (GetToolBehavior: 1000000 0000000 0000000 0000000).
- mwvSolidIntersectorFactory::ConvertTo_3axis_Intersectors (@180339130) turns each element that removes material into
  primitives and makes one intersector per element: "3x-CuttingEdge" (the flute: Cylinder diameter 10, DistToTip 0, Height 5 →
  mwvSolidCylinderIntersector) and "3x-Non CuttingEdge" (the shaft: Cone TopDiameter 14, BottomDiameter 10, ConeHeight 5,
  DistToTip 5, then Cylinder diameter 14, DistToTip 10, Height 40). So the shaft runs as a cone from the flute's diameter at the
  flute length to the shoulder diameter at the shoulder length, then a cylinder up to the tool length.
- "Solid-part (diameter 14 <= 14) of tool-element skipped in 3-axis-intersection" (l.547): a primitive no wider than what is
  below it is left out (a height field cannot see it).
- The cone becomes an mwvSolidIntersectorOneSide (vtable @180a97eb0, constructor @1804bbcc0) holding sweepers at +0xa8 (here one
  mwvConeSweeper, vtable @180a9b9e0, constructor at @180530db7: botR 5, topR 7, distToTip 5, height 5; made by @180539470).
  OneSide's per-move function is slot 2 @1804bc150 (each sweeper: slot 2 +0x10 the direction, slot 3 +0x18 the sweep to the end,
  slot 4 +0x20 finish). Decompiles: ~/mastercam-re/work/mw/v_oneside.c, v_cone.c, v_fact.c. Not ported yet.
- A collision-checked element is made smaller by 0.01 all round (the shaft with "110000": Cone 13.98 / 9.98, height 4.98,
  DistToTip 5.01; Cylinder 13.98 at 10.01, height 39.98), the engine's default collision tolerance (Mastercam sets its own
  through UpdateParameters).
- A shaft thinner than the flute changes no nail: the flute's cylinder lowers the whole column.

**The trace snap @180329060 (ported, viewer/mw_cut.c mw_cyl_linear).** Before a linear move is cut (@1800ff580, before the −z0
shift) its start is snapped axis by axis to the last move's end (kept per trace key in a hash map) within 1.1 × tol
(@180328ff0), then its end to its start within tol, tol = @18011ad70 (the workpiece box's largest size) × 1e-5; tool-axis
components ≤ 1e-6 are zeroed (+Z here: no change). Found with the real tramming-rod path: a 0.3 mm move with dy = −0.0014 on a
152 mm stock is a pure X move to the engine. mw_cut_oracle.sh: 4 snap cases, 82 of 82 identical; the first 3000 moves of
tramming-rod (MCAM_MW_TRACE) through the oracle and the port: every nail and the volume identical.

**Parts above the stock (verify.c vf_cut).** A move whose stamped parts (shoulder / shank / holder) start above the stock's top
for the whole move cuts and collides with the cutter alone in both engines, so it now goes through the port. In the misc scenes
that is nearly every move of a tool with a holder check (Mastercam's default), so their volumes are now ModuleWorks' (with the
nearest-nail bridge, MW-3 open).

**Test hook (ours).** MCAM_MW_TRACE=FILE writes the moves the port takes (and "# ours" for those left to our engine) as oracle /
mw_field_cli commands.

### 10.ac The display mesh: what Mastercam draws (decoded 2026-12-19, mw-engine-8; viewer/mw_mesh.c)

**Where Mastercam's triangles come from.** SimStreamAbstractRenderer (mwsimstreammanager) draws the stock from a buffer:
TriangulateInternal → UpdateRenderSettings (MeshColor from the stock colour and alpha, MeshQuality 1 = high / 2 = low by the
TriangulationHint, RenderOptions ShowEdges from the parameter adapter, the stock colour scheme) → the verifier's Render (slot 211,
+0x698) with its SimStreamAbstractRendererNativeImpl, an mwvIndexedAbstractRenderer. LegacyDraw (slot 180 Draw, mwverifier's own
OpenGL) is only used when there is no buffer. GetMesh (slot 18) is a separate path (STL export); its volume equals Render's.
- mwvIndexedAbstractRenderer (vtable @180a3c018): 0 dtor @1801e7550, 1 pure, 2 pure = drop group, 3 @180686bc0 stores +8,
  4 @1801bb840 Accept (visitor slot 0), 5 pure = triangles (group, TriangleVertex *, n, 1, uint32 indices, n, VertexAttributes *),
  6 empty @1803d7040 (called first with the same data), 7 pure = lines (group, LineVertex *, n, 1, indices, n).
  TriangleVertex = colour RGBA floats (byte / 255), position, normal (40 bytes); LineVertex = colour, position (28).
- One group per sub-volume (lines: group + the sub-volume count). Sub-volume size = (int)sqrtf(max(nx, ny)) (@1803eb170, stored
  at workpiece +0x16c); sub-volume (i, j) covers nails [i s, (i+1) s] × [j s, (j+1) s] inclusive, clamped, i fastest.
- Per sub-volume (@1801f5c40, mwvHeightFieldRenderManager::FillAbstractRenderer @1801f37d0 via the dispatcher @1801f6620):
  mwvHeightFieldRendererOptimized (vtable @180a57e60) slot 5 FastRenderSub @1802d2b40 for a sub-volume never cut (flag +0x11),
  else RenderSub @1802d66e0. FillAbstractRenderer emits the vertices in the order the triangles first use them.

**RenderSub @1802d66e0** (ported):
- @1802d3950 / @1802d9050: the leaf list. Above the cap (settings +0x650 = 8) a rectangle splits at floor((a+b)/2) into 4
  (size / 2); a leaf is flat if all its nails have one height (|z − z_first| ≤ 1e-5) and one colour.
- @1802d2e60: the grid vertices (every nail: x0 + ix dx, y0 + iy dy, z0 + h, h ≤ 0 → z0 and the bottom is not flat; normal = the
  nail's stored normal normalised; colour = the scheme's colour of the nail), index (iy − y0) W + (ix − x0).
- @1802d6a70 / @1802d8dc0 / @1802d8ec0: a flat leaf → @1802d5dd0 (two triangles on 4 new corner vertices, normal +Z, when a corner
  is above z0); a detailed leaf → @1802d6b20: each cell above z0 as two triangles over the shorter 3D diagonal; a triangle whose
  height span ≥ precision × settings +0x618 goes to the steep list (settings +0xa4e on), one whose 4 corner colours are not equal
  (compared as 32-bit integers - corrected in 10.bg; Ghidra showed float compares) to the multi-colour list; at the end of the leaf
  @1802d31e0 gives a multi-colour triangle the colour of its reddest vertex (all red equal: greenest) on new vertices, and
  @1802d91f0 → @1802d77b0 puts each steep triangle on new vertices with the colour of its lowest vertex and its own normal.
- @1802d4290: the field's outer walls (@1802d4340 x-min, @1802d4a70 x-max, @1802d46e0 y-min, @1802d4e30 y-max): runs of equal
  nail heights → one quad (@1802d0d10) from the height (≥ z0) down to z0, normal ∓X / ∓Y, the scheme's own colour.
- @1802d51f0: the bottom at z0, normal −Z: 2 triangles if the bottom is flat (renderer +0xb0, which FastRenderSub leaves as the
  sub-volume before set it), else every triangle so far mirrored (reversed).

**Not ported yet:**
- @1802d77b0's own normal for a steep triangle: it finds the move that cut the lowest vertex (nail +0x14: (v >> 2) − 1 indexes
  the colour scheme's tool trace list, scheme +0x290; @1800906c0, neighbours by @180091d60) and takes the horizontal direction
  from the move's path (line: the nearest point of the segment, 5 moves either way; arc: ArcCutChecker, the centre at
  +0x24 / +0x28), turned against the face normal with cos thresholds (cosf of 1.5184, 0.6109, π/2, 0.4363). The port uses the
  face normal @1802d20f0 (what @1802d77b0 itself falls back to at the stock's border). Walls therefore shade a little differently.
- The colour scheme (@1801b5c60 / @1801b42d0; scheme type at +8, own colour +0x278, ShowEdges +0x2c0): which colour a cut nail
  gets. With the oracle's default scheme a cut nail is 98 247 127 (alpha 0), an uncut one 0.
- The edge lines (ShowEdges: @1802d0870, @1802d13a0, @1802d22e0, @1802d0ed0).
- The engine's dirty marks (which sub-volumes Render sends again after a cut).

**Oracle.** `RENDER [file]` (mwv_oracle.c) gives Render our own renderer object and writes the groups this call sent:
"T group nv ni", then "v" (colour 4, position 3, normal 3) and "i" lines. tools/tests/mw_field_cli `RENDER file [oracle file]`
renders the groups the oracle file holds through viewer/mw_mesh.c (RenderSub for all of them after the first render, which is
what the engine does; Render does not finish a buffered cut). tools/tests/mw_mesh_oracle.sh compares them group by group:
**15 of 15 renders (7 cases: flat slot, two renders after more moves, ramp at precision 0.1 with the quadtree, ball, through cut,
odd box with dx ≠ precision, arc) with the same triangles, vertex order, positions and colours**; the normals differ only on the
steep triangles' vertices (1/4 to 1/2 of them; the ball floor most).

Findings on the way: the grid positions are summed along rows and columns (x += dx), not multiplied; a leaf works off its own
multi-colour and steep lists at its end; a nail's colour comes from its trace index (+0x14), not its id (+4, which stays −1).

**Handoff (next steps, in order; decisions of 2026-12-19 for mw-engine-9: do as Mastercam, no bridges of our own).**
State: branch mw-engine-9 = f7ff6687 + master (ff237c09); nothing of it is in verify.c yet. Test: tools/tests/mw_mesh_oracle.sh
OUTDIR (15/15 triangles / positions / colours; the normals line counts the steep vertices still off). Dumps in
~/mastercam-re/work/mw: v_rend.c, v_rend2.c (@1801f37d0 FillAbstractRenderer), v_rend3.c (@1801f5c40 the sub-volume loop),
v_tri.c .. v_tri4.c (the renderer), scratch tool r8/77b0.c (= v_tri3.c @1802d77b0 without the declarations).
1. **Colour scheme first (Q2 b).** @1801b5c60 → @1801b42d0 (~1000 lines, not dumped yet) with the scheme object at workpiece
   +0xe8 (+8 type: 1 in the oracle's default; types 2 / 16 / 10 take other paths in @1802d31e0 / @1802d77b0 / the walls;
   +0x278 own colour, +0x290 the tool trace list, +0x2c0 ShowEdges, +0x2c4, +0x2cc). Mastercam's side: SimStreamColorScheme
   .UpdateVerifierColorScheme (mwsimstreammanager), McamVerification SetDrawMode (slot 189) / GetColorScheme (slot 196) /
   SetMeshColor (194) / SetTargetColor; the draw modes VerifierUtil::WorkpieceDrawModes. In the oracle a cut nail is 98 247 127
   alpha 0. The colour is looked up from the nail's +0x14 trace index ((v >> 2) − 1), not its id.
2. **@1802d77b0's steep normal (Q3 b)** with the tool trace list it reads (scheme +0x290: @1800906c0 index → entry, @180091d60
   neighbours, @1800917d0 "is in the list", entry +0x10 the trace object: slot +8 start, +0x10 end, +0x28 accept a visitor
   (ArcCutChecker vtable), +0x24 / +0x28 the arc centre; @180091460 / @18007ea70 / @180263de0 / @180089590 the tool radius at
   +0x20?). What mw_cut records per move must match (the trace index the cut writes into nail +0x14). Then mw_mesh_cmp.py's
   normals count must reach 0.
3. **Which sub-volumes are re-sent** (sub-volume list entries 0x28 bytes at @1801f5c40's param_2: +0..+0xc the rectangle,
   +0x10 dirty, +0x11 never cut, +0x18 the triangle count sent): find who sets +0x10 / +0x11 on a cut (the oracle shows a
   sub-volume next to the move resent with no nail changed, so it is a box test, not a nail compare). The test CLI then needs no
   oracle file to know the groups.
4. **ShowEdges** lines (renderer slot 7, group + sub-volume count): @1802d0870 / @1802d13a0 / @1802d22e0 / @1802d0ed0 and the
   line part of @1801f37d0; Mastercam's GetShowEdges comes from the parameter adapter (UpdateRenderSettings).
5. **verify.c hook behind Q1 (a):** while the field exists and every cut so far went through the port, Verify's stock display,
   volume and cut-cell counts come from the field (mw_mesh.c over all sub-volumes, mw_field_volume); as soon as one cut goes
   through our engine, the columns as now (no lowering of nails for our engine's cuts). Add mw_mesh.c to verify_test.sh,
   horiz_test.sh, pencil_test.sh and the app's build lists when verify.c calls it. Then postreg + the Verify suites.
6. Then the shaft cone (mwvConeSweeper / OneSide, 10.ab), the holder, the bull, the stock rasterizer.

### 10.ad The colour scheme and the steep normals (decoded and ported 2026-12-19, mw-engine-10; viewer/mw_mesh.c)

**Mastercam's side.** ubvs MainWindowViewModel.UpdateColorScheme: Compare on → WorkpieceDrawMode 13 with the StockCompareColors;
Color Loop on → 3 (by operation: Add(k, Scheme[k % n]) for every operation) or 2 (by tool: Add(toolId, Scheme[toolColorIdx % n]));
else (the default) 12 with one entry Add(0, Scheme[0] = Yellow). SimStreamColorScheme.UpdateVerifierColorScheme: SetDrawMode (slot
189), GetColorScheme(mode) (slot 196) → the scheme's Clear (slot 8, @1800f5450) and Add(end, r, g, b) (slot 5, @1800f50e0: r g b
clamped to [0, 1], alpha 255, inserted at the lower bound of END). UpdateRenderSettings: SetMeshColor (slot 194, @180060c90) = the
StockColor with the stock alpha. Per move VerificationHelper calls SetOperation (slot 34) and SetTool(tool, ToolId).
**SetDrawMode** (@18005e1b0 → @18013e7d0) sets the scheme's +8: modes 1..14 → 2, 1, 9, 3, 7, 4, 10, 11, 12, 13, 14, 15, 16, 17;
9999 → 9999; others → −1. So Mastercam's modes are types 15 (12), 9 (3), 1 (2), 16 (13).
**The colour of a nail** (@1801b42d0; the nail's +0x14 word names its move history entry, (w >> 2) − 1, checked against the
history's size by @180091d60): type 15: never cut ((w >> 2) = 0) → the mesh colour (+0x278), else entry 0's colour. Type 9: the band
of the entry's operation (+0x68): ≤ end[0] → 0, end[k−1] < v ≤ end[k] → k, past the last → the last. Type 1: entry k of the
scheme with k from the map +0x300 (tool id → k; @1801b63f0); what fills the map is not decoded: the oracle gives k = the entry
whose end equals the tool id, else 0 (cases toolloop, and ends 1 / 2 / 3 against tools 5 / 7 → both entry 0). The alpha byte is
always the mesh colour's (+0x27b). Not ported: the projected-collision colour (+0x27c, scheme +0x288; Mastercam never calls
SetProjectedCollisionColor), the deviation types (2, 13, 14, 16 through @1801b5c60) and the other types (Verify never sets them).
Walls and bottom take the mesh colour. The oracle's own default (no DRAWMODE) is type 1 with a built-in list (tool 1 → 98 247 127):
the mesh cases now set Mastercam's scheme (DRAWMODE 12, SCHEME 12 0 1 1 0, MESHCOLOR = StockColor #F66D6D, alpha 0).

**The move history the display reads** (MwTrace in mw_field.h, filled by mw_cut.c per move number): the trace (a line: start /
end after the snap; an arc: the mwvSweepHelixToolTrace's start, end (slot 2) and centre +0x24 / +0x28 — the chords are not
entries), the operation, the SetTool id, the tool's revolved profile data +0x20 (@180089590; the oracle gives the cutter
diameter: arc cases with 5 / 8 / 12 mm flat and ball cutters and other lengths).

**@1802d77b0** (per steep triangle; constants read from the oracle with PEEK: DAT_180ebcab0 = 0, DAT_180ebcad0 = +Z, the cosines
0.0523358546 / 0.906307817 / 0.819151998): p = the slope at the first vertex's nail (@1802d15a0, one ring: the height
differences to the 8 neighbours weighted by their index offsets, 0 on the border), moved inwards up to 5 times while 0;
the vertices split into cut (index in the history, @1800917d0) and uncut; the colour is the lowest vertex's. Face normal when an
uncut vertex lies within 1e-5 of the lowest height, when none was cut, or when a vertex is on the field's border with z ≤ 0.
Else L = the lowest cut vertex, T its entry: if |face n.z| ≤ cos 1.518 or L's nail normal is within 1e-4 (squared) of +Z:
a line → the XY direction from L to the nearest point of the move paths, searching from T forward up to 5 entries, then from
(the index reached − 5) back up to 5 (stopping at the first path whose foot point lies inside the segment), turned against p
when p · n < cos(π/2); an arc → the radial direction from the centre (turned against p likewise), replaced by the direction to
the nearer of the arc's start / end when |start − c| < diameter / 3 + |L − c| and that direction · p > cos 25° and radial · p <
cos 35°. Otherwise every vertex keeps its own normal. Not ported: the scheme types 2 / 16 / 10's colour (@1802d1bd0 / @1802d1ef0)
and the +0x2cc pass (@1802d0660).

**Result:** tools/tests/mw_mesh_oracle.sh 23 of 23 renders identical in triangles, positions, colours **and normals** (cases
slot, two, fine, ball, thru, odd, arc, arc_ball, arc_cw, oploop (draw mode 3), toolloop (draw mode 2)); mw_cut_oracle 82/82,
mw_field_oracle 7/7.

**The sub-volumes sent again** (step 3; gdb watchpoint on a sub-volume's +0x10 in the oracle): the list (workpiece +0xa8, made by
@1803eb170: size +0x16c, counts +0x170 / +0x174) starts dirty; the cube (@1803ec900) sets every +0x11 (never cut). After each
simulated move mwvMoveSimulation::NonParallelPostProcessing (@18007eca0 → workpiece visitor @1802b67b0 → @1803eb580) marks the
sub-volumes the move's box reaches: @1803ea340 takes the nail range floor / ceil((box − origin) / spacing) clamped to the field,
divides by the size (a range start on a sub-volume boundary steps back one), and @1803eb580 stores the u16 1 at +0x10 (dirty,
+0x11 cleared). The render loop (@1801f5c40) sends the dirty ones (FastRenderSub while +0x11, unless the scheme type is 2 / 10 / 13
/ 14 / 16) and clears +0x10. **The move's box** (@1800fa600): the cutter part's cylinder (revolved profile data +0x20 diameter,
+0x24 length, +0x28 offset) swept from start to end (@18025a270), grown by max(diag · 1e−5 − r, diag · 1e−5 − length / 2,
key tolerance + 0) (@1800fb330): a line ±r in XY and [min z, max z + the flute length] in Z, an arc's chords each grown by the
chord tolerance and joined (oracle: (7.998, 2.998) .. (17.002, 12.002) for a 90° arc of r 5 with a 4 mm cutter). A move whose box
misses the workpiece box (+0x78 .. +0x8c) is not simulated (@1800ff580: no cut, no history number, no mark); the history number
is the history's size (an arc: one number, its first chord that reaches the stock). (The other test @1800ff580 can take, the
workpiece's slot +0x80 when +0x91 is 0, is not decoded; the oracle's cases match the box test.) Port: mw_field_mark, mw_cut.c
move_box; the port now numbers the moves itself (MwMoveIds.move is ignored), and mw_cut_oracle compares the move words in every
case (82 of 82 exact). tools/tests/mw_field_cli renders from the marks (no oracle file); mw_mesh_oracle 26 of 26 (new case air:
moves above the stock between cuts, an arc, a plunge).

**The hook into Verify** (step 5, MW-8 Q1 a; viewer/verify.c, cui_verify.c). VF.mw_ours is set by every cut our engine makes
(and by restoring an operation's snapshot: a new field would not hold what was cut before it), cleared by the uncut stock
(vf_new / vf_set_initial / vf_reset). While the field exists and mw_ours is 0:
- vf_mesh (cut-colour display: KEYRGB given, no CELLRGB) is the field's display mesh: @1801f5c40's loop (the dirty sub-volumes again,
  FastRenderSub while never cut, the renderer's state kept between calls) over mw_mesh.c, expanded to the 9-float vertices. The
  scheme is Mastercam's (MainWindowViewModel.UpdateColorScheme → UpdateVerifierColorScheme): mode 12 (Color Loop off) Add(0, the
  first colour), 3 (by operation) / 2 (by tool) one entry per key; the port's move carries the key as operation and tool id, and the
  key's colour is cui_verify.c vf_cut_rgb (which already takes a key's tool's colour by Toolnumber), so the colours are those of
  Mastercam's entries. Mesh colour = StockColor (UpdateRenderSettings). When the mode or a colour changes all sub-volumes are sent
  again (ours: the redraw that SetDrawMode makes is not decoded). Render does not stamp the pending end disk (as the DLL).
- vf_volume_removed = initial − mw_field_volume, after the pending stamp (the engine stamps before the stock is read: slots 243 /
  244 as --mwv VOLUME). The DLL counts nails below the stock's bottom (negative heights): a plunge 5 below the bottom of a 20 deep
  stock removes 25 deep (verify_test "the field: as mwverifier.dll", 1963.461 from the oracle).
- the "verify colours" test line counts nails (vf_mw_counts: never cut / per key), not cells.
Otherwise (and for Compare's CELLRGB, the initial-stock mesh) the columns as before. The columns are still lowered to the nails
(the old bridge) for everything else that reads them (stock model, Compare, collisions).
- The port's cutter length (MwCyl.len, the move box's height) is the flute length Mastercam passes: machsim @180435f50 +0x58 =
  the op tool's +0x290 (mcam_load.c flute_len) as it is (VfTool.mw_fl; Q3 b, mw-engine-11; the MCAM_MW_TRACE TOOL line now
  carries it). With 0 a move whose tip is under the stock's bottom boxed out the stock (a false rapid collision on tramming-rod's
  last retract, mw-engine-10).
- **Seeking back (Q2, mw-engine-11).** MachineSimulationPlayer.rst_JumpTo: a position at or before the current one, or a jump
  without forward motion (ApplyPrevStep / ApplyPrevOperation: JumpTo(.., false); the Collision Report's and the toolpath pick's
  JumpTo(.., true) to an earlier move), is MachineSimulation.JumpTo, which for a Verification only sets persistantStepContext:
  the stock keeps every cut. A later position runs rst_StandardPlay forward from the current one. The uncut stock comes back only
  with ResetSimulation / ApplyReset (VerificationHelper.ResetToInitialStock). cui_verify.c vf_seek does this now (no op-boundary
  snapshots any more; the loop restart and Reset call vf_to_start), so the field stays the stock after a seek back.

**Handoff (mw-engine-10 → next, 2026-12-19).** Branch mw-engine-10: 6320bd93 (colour scheme + steep normals), d3c0fd64 (dirty
sub-volumes, move box, the engine's move numbering), 92b6fa16 (Verify hook, Q1 a). Tests: mw_mesh_oracle 26/26 (triangles,
positions, colours, normals; groups from the ported marks), mw_cut_oracle 82/82 exact (move words compared in every case),
mw_field_oracle 7/7, verify_test OK (with and without MCAM_MW_ENGINE), postreg 0/16, misc re-blessed (15 scenes: volume, nail
counts, mesh sizes), op baseline only. Next, in order:
1. ShowEdges lines (renderer slot 7; @1802d0870 / @1802d13a0 / @1802d22e0 / @1802d0ed0, the line part of @1801f37d0; the oracle
   records the "L" groups). Mastercam's VerifySettings.ShowEdges default is off (our ribbon too), so nothing shows them yet.
2. The shaft cone (mwvSolidIntersectorOneSide + mwvConeSweeper, 10.ab), the holder, the bull, the stock rasterizer — each widens
   what goes through the port (now: flat / ball, Top plane, box stock).
3. Not decoded / open: the scheme types 2 / 16 / 10 and the +0x2cc pass; the type-1 map +0x300 filler (the rule is from the
   oracle); COS_D (cos π/2 taken as −4.37e−8, not PEEKed); @1800ff580's other test (workpiece slot +0x80 when +0x91 is 0); the
   redraw on a scheme change. Decided 2026-12-19: Q1 a (the scheme's colours, no red for a rapid's cut), Q2 c (seek back
   decoded and ported, above), Q3 b (the real flute length).

**Handoff update (mw-engine-11, 2026-12-20).** 53cff1e2 on 5a3fa33a: Q2 (seek back keeps the stock, as rst_JumpTo) and Q3 (the real
flute length) done; postreg 0/16, misc re-blessed (9 seek-back scenes), op baseline only. Next: ShowEdges (item 1 above), then
the shaft cone, holder, bull, stock rasterizer (item 2). Since the seek no longer restores, VF snapshots (vf_snap / vf_restore)
are used only by verify_test; mw_ours is now set only by our engine's cuts.

### 10.ae The edge lines (ShowEdges, ported 2026-12-20, mw-engine-12); the shaft cone mapped

**Mastercam's side.** The Verify tab's Quality group has Show Edges (ToggleShowEdgesCommand: ShowEdges = !ShowEdges;
CanApplyToggleShowEdges: simulation type 1 or 2) = VerifySettings.ShowEdges (SetDefaults: false). SimStreamAbstractRenderer
.UpdateRenderSettings builds VerifierRenderOptions (ShowEdges = GetShowEdges(), ShowColorEdges = false, ReduceTVertices = false) at
high quality, all false at low, and calls SetRenderOptions (slot 304, +2432; VerifierUtil::RenderOptions: int 0, bool +4 ShowEdges,
+5 ShowColorEdges, +6 ReduceTVertices, int +8 0) when they differ from what it read from the verifier at the start (GetRenderOptions,
slot 305). The engine starts with ShowEdges 1 and ShowColorEdges 1, so Mastercam always sets them (ShowColorEdges always 0). Quality
(McamSimStreamParameterAdapter.GetTriangulationHint): running and not fast-forward → LowQuality when VerifySettings.FastRendering (Turbo
Mode, default true), else HighQuality; fast-forward → Disabled (= high); not running → HighQuality. So the lines show only at rest
(or while running with Turbo off).
- mwvEngine_SetRenderOptions @180062310: copies the options to workpiece +0x9c / +0xa4; a ShowEdges different from engine +0x3b8 is
  stored and every sub-volume marked (@1800f6550(workpiece, 2)); ShowColorEdges goes to the scheme's +0x2cc (the +0x2cc pass
  @1802d0660, never on in Mastercam: not ported); ReduceTVertices to +0x150 +0xe4.
- SetMeshColor @180060c90 / scheme Add @1800f50e0 / @1801f5c40 convert colours with CVTPS2DQ (round to nearest, ties to even): alpha 0.5
  → 128 (was truncated in mw_mesh.c; fixed).

**The lines** (renderer +0x90, a deque of index pairs into the sub-volume's vertices, with its lowest / highest index at +0x58 / +0x5c;
cleared per sub-volume @1802d9e20; only while the scheme's +0x2c0 ShowEdges):
- @1802d5dd0 (flat leaf, also FastRenderSub): @1802d0ed0(a, b, e, d) over its corners: those on the field's border (ix 0 or ≥ nx − 1,
  iy 0 or ≥ ny − 1; vertex +0x1c / +0x1e): 2 → one line; 3 → from the first to each other sharing its ix or iy, then from the third to
  each of the first two sharing its ix or iy (a corner can give the same line twice, as there); else none.
- @1802d6b20 (detailed leaf), per triangle before it is classified: when the scheme's +0x2c4 differs from the settings' +0x2a8 (both 0.1
  here: Render never meets it; only GetMesh sets +0x2c4 for a while) @1802d0870 (the sharp edges, @1802d3da0: c = +0x2c4, k = 1 − c,
  |na·n| < k, |nb·n| < k, |dz| < precision, |na·d̂| < c, |nb·d̂| < c, na·nb > k); for a cell on the field's border (ix < 1, ix + 1 ≥
  nx − 1, iy < 1, iy + 1 ≥ ny − 1) @1802d13a0 (a triangle with exactly two vertices on the border: their line).
- At the leaf's end, after the steep triangles (+0xa4e) and only when +0x2c4 equals +0x2a8: @1802d22e0 over the steep list: the
  vertices within 1e-5 of the triangle's top (start −3e38, DAT_180e5641c) whose nails are local maxima (@1802d4070: inside the outer
  ring, no neighbour of the 8 higher); exactly two → their line (a ridge between cuts).
- @1801f37d0 sends them (when the dispatcher's flag and there are any; else slot 2 drops the group if it had lines) as slot 7 (group +
  the sub-volume count, LineVertex *, n, 1, indices, n): the vertices in the order the lines first use them, the colour param_10 =
  @1801f5c40's: settings +0x698 = 0 → (0, 0, 0) with the mesh colour's alpha (byte / 255 by DIVSS, then CVTPS2DQ), else red.
- Port: mw_mesh.c (MwMeshOpt edges / sharp / edge_col, MwMBatch lv / lix, mw_mesh_edge_colour). tools/tests/mw_mesh_oracle.sh now
  compares the L groups too: **34 of 34 renders identical** (cases: every earlier one with RENDEROPT 1 0 0 (Mastercam with Show Edges on),
  edges (on, then off again), edges_ball (ball, through cut, arc, alpha 0.5), off (Mastercam's default)). The per-triangle sharp-edge
  path is ported but no case reaches it.
- App: VfSimSettings show_edges / fast_rendering (read from the settings file), the ribbon's Show Edges is live (simwin.cpp), VF mw_edges
  = show_edges && !(running && fast_rendering), vf_mesh_lines, scene_set_verify_lines (black 1 px lines, LEQUAL depth: how Mastercam's
  renderer draws them is not decoded, ours). Lines only while the field is the stock (MW-8 Q1 a). verify_test checks off / on.

**Oracle additions.** RENDEROPT e c t / RENDEROPT? (slots 304 / 305), SHARPCOLOR (198), SETF slot value / GETF slot (float setters /
getters), and CUTSIMLOG now prints the engine's trace itself ("LOG ..." lines: the sink @180030770 is redirected; no gdb needed).

**The collision tolerance (step 2 groundwork).** The engine starts with 0.004 for the flute / shaft / arbor / holder tolerances (GETF 102
.. 108). Mastercam's VerificationHelper.UpdateParameters sets CollisionTolerance (slot 99) = SimulationSettings Tolerances
.CollisionTolerance (SetDefaults 0.006), which sets flute, shaft and arbor (GETF 102 / 104 / 106 = 0.006), and HolderCollisionTolerance
(slot 107) = 0 (SetDefaults). A collision-checked element is shrunk by its own tolerance: shaft "110000" with 0.006 → "Cone TopDiameter
13.988 BottomDiameter 9.988 ConeHeight 4.988 DistToTip 5.006", sweeper "cone (botR=4.994, topR=6.994, distToTip=5.006, height=4.988)",
Cylinder 13.988 at 10.006 height 39.988 (skipped: no wider than below); SETF 103 0.02 → 13.96 / 9.96 / 4.96 / 5.02. (10.ab's "0.01" was not
the engine's default.) Open: whether Mastercam's 0.006 / 0 are scaled for inch parts (SimulationSettings defaults are floats; not checked).
Oracle effect of the cone (flat 10, flute 5, shoulder 14 at 10, BEHAV 100000 100000, cut at z 12 in a 20 high box at precision 0.5):
volume 13586.60 against 13691 with the flute alone.

**The cone sweeper, as far as mapped** (mwvConeSweeper vtable @180a9b9e0: 0 dtor @180538d00, 1 @18053d9e0, 2 @1805405b0 the move, 3
@180542df0 the start, 4 @18053f300 the finish, 5 @180549ec0, 6 @18054a080, 7 @180176720, 8 @18054a6c0, 9 @18054a660, 10 @18053c310; dump
v_cone.c; OneSide's per-move @1804bc150 calls slot 2 for each sweeper, slot 3 with the end frame, slot 4 when the move is not buffered).
The object is 0x1e48+ bytes: +0xa78 the swept cone surface (built by @1805ca8f0 for a move, @1805caae0 when the move turns, @1805ca830 for
no motion: then @1805c6330 / @1805ca2f0), applied by @180542330 as 5 parts (@1805c9fd0 / @1805ca070 / @1805ca110 / @1805ca1b0 / @1805ca250:
each a row range at +0x9e0.. with min / max at +0x9e8 / +0x9ec) through @180548820 (→ @180549470 when the part's +0x54 is 3e38, else
@1805c6a20 + @1804fde70, not dumped); +0x1548 and +0x1960 the two end circles (flags +0 / +1 / +0xc, radius +8; @180542080 / @180541ec0 /
@180541f50 → @1805c5cb0 / @1805c5b60 → @180549d10 at +0x2d0); +0x1d84 the frame, +0x1e04 the end position (9 floats + 4 bytes, slot 3),
+0x1e2c "started", +0x1e30 the previous move (@180538bd0 / @18054dad0). The move descriptor's bytes +0x14 / +0x15 / +0x17 pick the
variant. Nothing of it is ported.

**Handoff (mw-engine-12 → next).** Branch mw-engine-12: 684ec2a2 (edge lines + colour rounding), 1ffbe445 (app: Show Edges), 3a986ad6
(oracle SETF / GETF / LOG). Next, in order (unchanged): 2. the shaft cone: dump the missing callees (@1804fde70, @1805c6a20, @18054db70,
@18033e280 / @18033e0d0, the 5 part getters' builders in @1805ca2f0) with DecompDeep depth 3, make an oracle case set (mw_cut_oracle: TOOLS
+ BEHAV 100000 100000 and 110000 with SETF 99 0.006 / SETF 107 0 as Mastercam, plunges / lines / ramps where the cone reaches the stock,
compared nail by nail), port it (mw_cut.c beside the cylinder), then let verify.c send moves whose shaft reaches the stock through the
port (VfTool's shoulder data → TOOLS, Mastercam's behaviour bytes from the Collision Checking menu, 10.aa); 3. the holder; 4. the bull
(torus), the stock rasterizer. Open: the low-quality mesh (MeshQuality 2 while running with Turbo Mode) is not ported: does slot 5 change
the triangulation?

### 10.af Collision tolerances by units; MeshQuality; how the edge lines are drawn; the shaft cone's call map (mw-engine-13, 2026-12-20)

**Q1 (a): the collision tolerances in inch and metric parts.** UBVSLauncher.operationHander_SetCustomSettings (first launch of the
session): `SettingsProvider.Instance = Helper.CreateDefaults(mwDataProvider.Units)`, then the per-user MastercamSimulatorDefaults.xml
is deserialised over it when it exists. UbvsSimulationSettingsProviderHelper.CreateDefaults(unit) = new SimulationSettings(new
UbvsCustomSettings()) (SetDefaultValues: Tolerances CollisionTolerance 0.006f, TargetTolerance = CollisionTolerance,
HolderCollisionTolerance 0f) + UpdateUnits(settings, unit). UbvsCustomSettings.ToleranceUnit defaults to **Imperial** (2; Unit: Metric
1, Imperial 2), so **the 0.006 is in inches**. UpdateUnits converts when ToleranceUnit differs from the job's units:
ToolVectorLength, CollisionTolerance, TargetTolerance, HolderCollisionTolerance, SaveStlTolerance, MaxSegmentLength, every
StockCompareColors EndValue and StockToLeave by UpdateValue (inch → mm: Math.Round(25.4 v, 4); mm → inch: Math.Round(0.03937007874015748
v, 4); the float overload through double), then sets ToleranceUnit. SimulationSettingsProvider calls it again whenever Instance is set
and after Deserialize (SetDefaultValues(skipNonNullValues) first). The shipped file (mastercamsimulatordefaults.x) holds 0.006 / 0.006 /
0 and ToleranceUnit Imperial. So: **inch part 0.006 in, metric part 0.1524 mm** for the flute / shaft / arbor (SetCollisionTolerance,
slot 99), holder 0 in both. (10.ae's "Mastercam 0.006" for the metric oracle cases is therefore the inch value; Mastercam passes 0.1524
on a metric job.)
Port: cui_verify.c VfSimSettings coll_tol / holder_coll_tol (built-in 0.006 / 0, read from `<Tolerances>`), and the launch's unit
update now rounds as UpdateValue (vf_upd_value: rint(k v · 1e4) / 1e4, also for StockToLeave and the compare ends, which were
scaled without the rounding). Nothing reads coll_tol yet (the shaft port will: TOOLS shrink = this tolerance).

**Q2 (a): what MeshQuality 2 (Turbo playback) changes.** McamVerification.SetMeshQuality → slot 5 mwCutSimDecorator::SetMeshQuality
@18001d470 → mwvEngine_SetMeshQuality @180060eb0: the bin recorder logs it, the value goes to ((engine +0x260) +0x188) +0x2d0, and a
value different from the old one calls mwvEngine_ForceRedraw @18004aa60 (@1800f6550(workpiece, 2): every sub-volume dirty, the
redraw counter engine +0x10 + 1). The only other reader found is GetMesh (@18009dd30, the STL export), which swaps in the export
quality (+0x2f0) for its own triangulation and restores it. **Oracle:** all 15 mesh cases run with MESHQ 1 and MESHQ 2 from the start:
34 of 34 renders byte-identical (triangles, vertices, normals, colours, lines). So for the height field Render, quality 2 only resends
everything when it changes (the resent never-cut sub-volumes come out with the bottom left by the renderer state, as for a ShowEdges
change). Port: VF.mw_quality (cui_verify.c: 2 while running with Turbo Mode, else 1, as GetTriangulationHint), verify.c marks every
sub-volume dirty when it changes; tools/tests/mw_field_cli MESHQ; new mesh case quality (4 renders, the switch to 2 and back):
**mw_mesh_oracle 38 of 38**.

**How Mastercam draws the edge lines** (mwsimstreammanager SimStreamAbstractRenderer.DrawAbstractRendererData): glPushAttrib(all),
glEnable(GL_COLOR_MATERIAL); glEnable(GL_POLYGON_OFFSET_FILL) + glPolygonOffset(1, 1) for the triangle groups; glDisable(
GL_POLYGON_OFFSET_FILL); then the line groups through DrawDisplayListData<1, picking, vbo> (-Module-.cs l.187811): glLineWidth(
paramAdapter.GetLineWidthScale() = SimulationSettings RenderingSettings.LineWidthScale, SetDefaultValues 1f, not in the shipped file),
GL_LINES with the LineVertex colour (RGBA floats: (0, 0, 0, mesh alpha), 10.ae) and positions; glPopAttrib. The depth test is the
view's state (not set here; the glDepthFunc(GL_LEQUAL) in the same file belongs to the zoom box retriever). Port: scene.c draws the
verify stock's opaque triangles with the polygon offset (1, 1) and the lines after them with glLineWidth(LineWidthScale) and the view's
GL_LESS (was: LEQUAL, 1 px, no offset); cui_verify.c reads RenderingSettings LineWidthScale (scene_set_verify_line_width).

**The shaft cone: call map** (new tools/peloader/mwv_callmap.sh CASE ADDR...: gdb counting breakpoints; new cases
tools/tests/mw_cone_cases/*.case: flat 10, flute 5, shoulder 14 at 10, len 50, BEHAV flute + shaft cutting, box 40 × 30 × 20 at 0.5):

| function | x_in | diag | ramp | plunge | coll | chain |
|---|---|---|---|---|---|---|
| slot 2 @1805405b0 (move) | 1 | 1 | 1 | 1 | 2 | 2 |
| @1805caae0 (a move after a move: the turn) | 0 | 0 | 0 | 0 | 1 | 1 |
| @1805ca8f0 (parts of a move) | 2 | 2 | 2 | 2 | 2 | 2 |
| @180542080 (end circles) / @180541f50 (circles at a turn) | 2 / 0 | 2 / 0 | 2 / 0 | 2 / 0 | 2 / 2 | 2 / 2 |
| finish @18053f300 | 1 | 1 | 1 | 1 | 1 | 1 |
| @180549470 (a part with +0x54 = 3e38) | 4 | 4 | 4 | 4 | 8 | 8 |
| @1805c6a20 mwvConeSurface + @1804fde70 rows | 2 | 4 | 4 | 1 | 4 | 4 |
| @180523640 (cone surface nail writer, per row interval) | 58 | 64 | 66 | 48 | 61 | 64 |
| @180549d10 (plane / disk dispatcher) | 7 | 7 | 6 | 6 | 11 | 11 |
| @1804fe680 (plane, via @180550aa0) | 2 | 2 | 2 | 0 | 4 | 4 |
| @1804fe3d0 (horizontal plane, via @180550a90) | 2 | 2 | 1 | 1 | 2 | 2 |
| @1804fd750 (via @180551250) | 0 | 0 | 3 | 0 | 0 | 0 |
| @180500a20 (via @180551720) | 0 | 0 | 0 | 0 | 3 | 3 |
| @1804fe930, @1804fe120, @1805005b0, @1804fd2f0 | 0 | 0 | 0 | 0 | 0 | 0 |

Oracle volumes (initial 24005): x_in 20565.0723, diag 20864.7285, ramp 21672.3262, plunge 23311.6055, coll 21744.9668, chain
21586.6055. (A move whose end cones lie outside the stock — X from −10 to 50 — never reaches @180523640: the side planes and disks do
the work.)

**The pipeline, as far as read** (source file named in its trace: mwcutsim mwVerifierCore SolidIntersection mwvSIConeSideProjection.cpp):
@1805ca8f0 projects the cone's side along −Z (frame (0, 0, −1), @18048a310 / @18054d8f0) at the move's start frame (+0x1c of the cone
sweeper's frame) and at its end (@1805c6330 → @1805cc1d0 angle-interval sets), combines them (@1805ccce0 complement, @1805cca20 split
into the start-only / end-only intervals) and makes the parts from each set (@1805ca2f0 → @1805ccdf0 / @1805c9000; "Both additional
segments full" warning at l.0xd2); @180542330 then sends the five part lists (@1805c9fd0 / @1805ca070 / @1805ca110 / @1805ca1b0 /
@1805ca250: each a row range +8 / +0xc with its border list +0x10 / +0x18) through @180548820: a part whose +0x54 is 3e38 is a plane-like
face (@180549470: the 0.0009 test on n · d chooses a plane @18033dda0 → @180549d10, else the swept variants above), any other a cone
face (@1805c6a20 builds mwvConeSurface: +0x84..+0x8c the axis in the frame, +0x90 = (+0x58)², +0x98 the discriminant, flags +0x9c /
+0x9d, sign +0xa0), rasterized by @1804fde70: per row i (field +0x30 · i + +0x34) · +0x24 + +0x2c, the border segments' slot 1
intervals clipped to the field's columns (@180373650 / @180373510 / @1803735b0), each interval to @1804f9490 → @180523640. @180523640
(3061 lines decompiled; alone in ~/mastercam-re/work/mw/v_cone_523640.c) is the 4-wide SIMD nail writer: per 4
nails the frame transform (@18053d700: quaternion + position; identity for +Z tools, so its products by 0 / 1 are exact), the cone
height, the nail compare and write (@1804d2330 the move word, @1802fab40 the block dirty mark). Dumps: ~/mastercam-re/work/mw/v_cone.c,
v_cone2.c (callees of @1804fde70, @1805c6a20, @18054db70, @18033e280, @18033e0d0, @1805ca2f0, @180548820, @180549470, @180542330, depth 3).

**Handoff (mw-engine-13 → next).** Done here: Q1 (a), Q2 (a), the edge lines' drawing, the cone call map and case set; the cone port
itself is not started (no code in mw_cut.c). Next, in order:
1. The cone port, nail by nail against tools/tests/mw_cone_cases (add a TOOLS / BEHAV / SETF reader to tools/tests/mw_field_cli.c and a
   mw_cone_oracle.sh modelled on mw_cut_oracle.sh). Suggested order: x_in first (it only needs @1805ca8f0's parts for a straight move,
   the plane @1804fe680 / horizontal plane @1804fe3d0 rasterizers and @180523640 for the end cones); read @1805c6330 / @1805cc1d0 /
   @1805ccce0 / @1805cca20 / @1805ca2f0 / @1805ccdf0 / @1805c9000 for the faces and their border segments (their slot 1 = the row
   interval), then @180523640's per-nail formula with the identity frame; then ramp (@1804fd750 via @180551250), plunge, diag, the turn
   (@1805caae0, @180541f50, @180500a20 via @180551720: coll / chain), and the start / finish stamps (@1805c7d40, @18053e8c0, @18053eda0,
   @18053f300).
2. Then verify.c: a move whose shaft reaches the stock goes through the port (VfTool's shoulder → the TOOLS parts; the shrink =
   vf_set.coll_tol when the shaft is collision-checked, 0.1524 mm / 0.006 in); the holder, the bull, the stock rasterizer as in 10.ae.

### 10.ag The shaft cone ported for moves along X / Y and vertical moves; Mastercam's shaft cuts as the flute (mw-engine-14, 2026-12-20)

**Mastercam never sends a cone.** The shaft Mastercam builds starts at GetCuttingDepth + 1e-7 (machsim @180435e40, 10.ab;
GetCuttingDepth = the flute length, part_tools.md). The oracle with that shaft (`TOOLS END 10 50 5 14 5.0000001`, and inch `TOOLS
END 0.5 2 0.75 0.625 0.7500001 2`) logs "3x-Non CuttingEdge Cylinder diameter :10 DistToTip:5 Height:45" (the flute's diameter, not
the shoulder's) and its nails are byte-identical to the flute alone (cases mcam_shaft, mcam_shaft_in). So in Mastercam's Verify the
shoulder of a flat end mill removes no more than the flute; the cone sweeper below is only reached by a shaft starting above the
flute (the oracle's TOOLS cases). **App (step 2):** vf_cut no longer counts a shoulder that is not collision-checked (Mastercam's
default, 10.aa) among the parts that keep a move out of the port; a collision-checked shoulder (shrunk by vf_set.coll_tol, then
checked) still goes through our engine (collision checking is not ported). verify_test OK.

**The cone port** (viewer/mw_cone.c, mw_cone.h; oracle-only: verify.c does not call it). Tools: tools/tests/mw_cone_oracle.sh (the six
mw_cone_cases + 22 inline cases, nail by nail before and after VOLUME): **24 of 28 identical, 4 not ported** (cases_diag, cases_ramp,
cases_coll, cases_chain: a diagonal move or a ramp). Identical: X / -X / Y / -Y moves (two precisions and origins, deep, leaving the
stock, at its edge), plunges and retracts, turns (X then Y, back, plunge then X, X then plunge, chains of four), gaps.
- Faces of a move in the plane (oracle traces, gdb at the three writers): the start cone's back half, the start's bottom disk
  (horizontal, @1804fe3d0), the two side planes (@1804fe680), the bottom disk swept (horizontal); the end cone's front half at the
  finish (@18053f300: the next move or VOLUME). A vertical move: nothing of its own, the whole ring at its end at the finish.
  Horizontal disks never come out below the flute and are not written.
- Cone face (mwvConeSurface @1805c6a20; nail writer @180523640): frame +0x68 = (sin, cos, sin, cos of the turn / tilt) = (0, 1, 0, 1)
  and the apex at +0x78 (bottom centre z +0x10 minus +0x58 = rb / k) for every move seen; d +0x84 = (0, 0, 1); c +0x90 = k²; A +0x98
  = d0² + d1² − d2 c d2; t = (sqrt(B² − 4AC) + B) / (−2A) (+0x9d set), height zref + t. The 4-wide path and the scalar tail differ in
  their sum orders and in the normal: SIMD (0 − h0, 0 − h1, k ρ) with the axis only at ρ == 0, scalar (−h0, −h1, ρ k) with the axis
  below 1e-6; both turned back by the frame (@1805481c0) and times +0xa0. Lane x = (lo + 1) dx + x0 + {0, dx, 2dx, 3dx}, + 4 dx per
  group (the stack arguments of @1804f9490 / @1804f9820, gdb); the tail x = col dx + x0. Same for the plane writer @18052a060: z =
  ((d − nx x) − ny y) / nz (SIMD: inv · (...)).
- Plane (@180550aa0 / @180550b40): n turned up, inv = 1 / nz, d = (ny py + nx px) + nz pz through the top generator point
  P + o rt + (0, 0, zt) (oracle d). n = (−o cos, sin) with the zero component −0, but +0 on the side whose normal points the positive
  way across a move in the negative direction (**fitted to the oracle**: the faces' normals come from @1805ccdf0's parts via
  @18054d8f0, not decoded; a diagonal needs that decode: its two planes have nz 0.37139073 and 0.371390671, a rotation's rounding).
- Borders: line segment slot 1 @180552200 (x = (y − y0) · (+0x3c) + x0; horizontal ones +0x38 skip), circle @1805c54c0 / @1805c4900
  (the half chord, the hole cut @1805c5850 only when hi(left) < lo(right)), column bounds @1805523d0 / @180552450 = floor((double)((x
  ± 1e-5) − x0) / dx) (the grid's +0x10 epsilon), rows the same way; the composite cone side segment @1805c9930 (two diameter lines,
  the inner and outer circle) gives the half rings.
- Ids: the shaft writes tool index 2 (the nails' move word + 1); at a turn the corner's faces carry the last move's ids (+0x1e30),
  written as: the last end face behind the new move, then ahead of it, then the new back half outside it (oracle turn_odd: the
  corner rows start at the centre column). Down from the last end the last end face is dropped (CUT rc 0, nails untouched); a retract
  stamps it (rc 1).
- Not decoded: the mwvCone constructor (k, apex, sin / cos are closed forms that match the oracle's TOOLS geometry), the shrink by the
  collision tolerance (the shaft collision-checked), the turn path @1805caae0 itself (the order above is fitted to six turn cases).
- Trace aid: MWCONE_TRACE=FILE (mw_cone.c) prints "C|P row lo hi" per face row as gdb at @180523640 / @18052a060 does; the gdb script
  is in the handoff's scratch (break at the writers, print r8 and [rsp+0x28] / [rsp+0x30]; the cone struct at rdx +0x10 .. +0xa0).
  New dumps: ~/mastercam-re/work/mw/v_cone3.c .. v_cone6.c (plane writers, rows, borders, frame helpers), d_plane.txt / d_rowcall.txt
  (disassembly of the lane set-up).

**Handoff (mw-engine-14 → next).** Since Mastercam's shaft is the flute's cylinder, the cone (diagonals, ramps) matters only for the
oracle's TOOLS; the useful next steps for Verify are: 3. the holder (mw2dContour in mwHolderDefinition @180372da0 / @1803c3f50; the
holder is collision-checked by default and removes material: how it reaches the field), the arbor (GetArborDiameter, @18084a2f0:
does it cut wider than the flute?), 4. the bull nose (torus intersector, 10.y), the stock rasterizer. Questions: see the report.

### 10.ah The arbor; tools of several elements; the move filter; the chords' tolerance (mw-engine-15, 2026-12-20)

**The arbor Mastercam sends** (machsim, Ghidra ghidra_machsim; dumps in the mw-engine-15 scratch arbor1-3.c). The Verify path
@180837a90 calls @1808357b0 (at 0x180837b96, param_6 = 0). It builds the arbor first: @18084a2f0(out, op tool, &units, flag) →
@18084a820, by GetShankType:
- 0 (straight): @18040f0d0(arbor, &ArborDiameter, &(L − ShoulderLength), units), a cylinder contour (d/2, 0), (d/2, len)
  (@18040f470; empty when |len| ≤ 1e-6).
- 1 (tapered): |TaperLength| > 0.001 → (SD/2, 0), (AD/2, TL), (AD/2, L − SL), else (AD/2, TL), (AD/2, L − SL), via @18040f1f0.
- 2 (reduced neck): (SD/2, 0), (ND/2, (SD − ND)/2), (ND/2, TL − (AD − ND)/2), (AD/2, TL), (AD/2, L − SL).
- L = GetTruePhysicalLength (+0x870) with flag 0 (Verify), else the op tool's +0x298 OverallLength.
The definition sits at +0x18 (@18084afb0), is copied by @1803fa880 (vtable @180d3c588) and passed to mwEndMill @18040ed20 as its
arbor. The engine places it at DistToTip = the mill's length +0x60 ("3x-Arbor Cylinder diameter :16 DistToTip:50 Height:30",
oracle log). A second caller of @1808357b0, @1808372a0 (0x180837723, 0x180837edd), passes its flags through: not looked at.
Oracle: `ARBOR CYL d len | ARBOR PTS n r0 z0 ... | ARBOR NONE` (tools/peloader/mwv_oracle.c make_arbor), for the next TOOLS.

**Elements.** The factory @180339130 makes one intersector per element (1 CuttingEdge, 2 Non CuttingEdge = shaft, 3 Arbor, 4 Holder),
each made the first time its own box reaches the workpiece; the within-element skip ("diameter <= ...") is not applied across
elements (an arbor narrower than the flute is still made). Per-element profile data (gdb at 0x1800ff8b0, r8 +0x20 / 24 / 28:
diameter / length / offset): flute 10 5 0, shaft 14 45 5 (the shoulder's diameter for the box; it cuts with the flute's), arbor 16
30 50. A nail's tool index is the element type (move word & 3 = type − 1).

**Per move** (IterateOverMoves @180082330 → @18003d530):
- @180053640 filters: the move is skipped (no history entry, no number) when the box from @1802589d0 misses the workpiece's
  (+0x54 .. +0x68). @1802589d0 (param_10 = 1) is the union over ALL elements, cutting or not, of @180258f90 → @18025c820: the
  element's cylinder (radius = +0x20 / 2, offset +0x28, length +0x24) swept over the trace's chords (@180259870, for +Z: xy ± r,
  z [min + off, max + off + len]), grown by @18024fb90's tolerance (0 for lines, the chords' for arcs) (+ a safety distance with
  behaviour byte 5: Mastercam does not set it).
- Then @180059380 adds the history entry, @180068e30 → SimulateMove @180080350: @18007f260 collects the elements that remove
  material / are checked / have a safety distance; @18007f120 reverses that list unless the tool is not revolved, the axis' z < 0,
  or IsDrillingAlongOrientation (@1802504d0: axes parallel @18024fa60, |axis × (e − s)|² ≤ 1e-6 (@1802508d0) and axis · (e − s) < 0).
  So a plunge runs flute, shaft, arbor; every other move arbor, shaft, flute. (The workpiece's other branch,
  TipIsMovingStartOrientationDownwards @180251360, is not the field's: a ramp down runs reversed, oracle.)
- @18007f370 → @1800809d0 → @18007f480 / @18007fed0 → IntersectMove @1800fb860 → @1800fb680 → … → @1800ff580 per element: its own
  box test (@1800fa600), its own snap (@180329060, keyed by the element's uniqueId +0x44), its own intersector.

**The chords' tolerance** (@180252540: min(+0x94 / 10, extent × 1e-4)). The extent is @18011ae20: slot +0x20 of the workpiece fills
its grid's three axes {n, spacing, length, origin} and @18039be60 takes the largest length. For the nail field the third axis is
(0, 1, 0, 0) (gdb at @18039be60: "40 30 → 40, 30, 0"), so the extent is max(lx, ly): the stock's height is left out. The port took
max(lx, ly, lz) before; that differed only for a stock taller than it is wide (found with tall_arcs: a stock 40 × 30 × 80).

**Port** (viewer/mw_cut.c, mw_cut.h `MwTool`): mw_tool_add(type, kind, r, zoff, len, box_r, cuts), mw_tool_linear / mw_tool_arc /
mw_tool_finish / mw_tool_peek. tool_filter is the decoded filter (the arc's box over its chords from arc_chords); tool_drills the
decoded order; the move gets the history's next number once the filter passes, even if no element's box hits. NOT DECODED, flagged
in the code: which element's snapped trace the history entry keeps (the port: the first element, in the move's order, whose box hit;
they differ only for moves shorter than the snap tolerance in an axis); with none, the raw trace. The arc refactor (arc_chords +
chord_cut) is behaviour-neutral (mw_cut_oracle 82 / 82).

**Oracle** tools/tests/mw_arbor_oracle.sh (nail by nail before and after VOLUME): **31 of 31 identical**: the arbor alone in the
stock, shaft + arbor, three moves, only the arbor's box reaching the stock, plunge, retract, ramps, diagonal, gap, an odd grid,
ball, a narrow arbor, no SetToolBehavior, the filter cases (a move numbered only because the shaft's / arbor's box reached the
stock, also an arc), inch, arcs, tall stocks (pocket, chain, arcs at and off the edge, ball, odd grid). (Second round, below: 40 of 40 with the
block clip, cuts below the stock's bottom included.)

**Second round (after the coordinator's answers: do as Mastercam, no guesses in the app path).**
- *The move history keeps the move as it came.* @180059380 → @18008e120 stores the move before the simulation; the snap @180329060
  works on @1800ff580's local copy (local_3a8), which goes only to the intersector. Oracle-checked: two new mesh cases (snap_ball,
  snap_end: moves the snap changes) match with the raw move and differ in the normals with the snapped one. Both paths (single
  cylinder and MwTool) now store the raw move, so the "which element's snap" question is gone. mw_mesh_oracle 42 / 42.
- *GetTruePhysicalLength* (0x1803a5bd0) returns +0x870 as it is, so a tool without one has L = 0 and a negative arbor length
  (−ShoulderLength). The engine's profile data for a negative arbor reads offset la + len, length −len (gdb at 0x1800ff8b0: "16 45 5"
  for ARBOR CYL 16 −45), but its nails match neither that cylinder nor one from la (volumes −11070 against −14763 / −3153): not
  decoded, so a negative arbor length (and so a tool without a true length) goes through our engine.
- *Shoulder diameter ≤ 1e-12*: @180435e40 fails (error 0x889); what the conversion does then is not decoded: our engine.
- *Rapids*: which element's cut Mastercam reports as a rapid collision goes through the engine's report (not decoded), so a rapid
  whose shaft or arbor box reaches the stock (mw_tool_reaches) goes through our engine; otherwise only the flute can cut.
- *The block clip* @1802f9c30 → @1802f9310 (decoded; gdb at @1802f9310: blocks of 10 × 10 nails, counts ceil(n / 10), maximum from
  −3e38 by @1802fc5f0). It narrows a kernel's x / y nail ranges to the bounding box of the blocks with 0 < max and z < max (peeling
  whole block lines off the four sides), cut to the given ranges and the grid; the kernels clamp their rows to it and the row writers
  their columns (@1804d4850 reads +0xc / +0x10 of the clip record). Ported in the disk (@1804df6c0 / @1804dfe90, z = the disk's),
  the flat ramp (@1804da7e0 / @1804dc3d0, z = min(z0, z1)), the sphere (@1804c9b80, z = centre − R) and the ball band (@1804ccc90,
  z = min centre z − R). This is what kept the shaft's face at −35 in the chain case above. The other callers (@1804c9550, cad30 /
  cb360, cc510, ce250 / ce9d0, da0b0, dbcb0, df4a0 / dfc80, e0c40 ... f3b60: the kernels' other variants and the bull's) are where
  those kernels get ported.
- *The material test* (workpiece slot +0x80 @1803ebad0 → @1802fb530, called by @1800ff580 with the element's box before the snap,
  the intersector's creation and slot 1): the move is not simulated when its box misses the workpiece or no block under the box's
  x / y has 0 < max and box bottom − z0 < max. It keeps its history number (taken upstream). Found with gdb: a move over a floor
  already cut never reached slot 1.
- *Slot 1's early exit* (@1805bf440: @1805beff0 ends ± R not below their nails (@1805be2b0), @1805beea0 block max over the move's
  rectangle ± R ≤ min z; on for the Verifier, settings +0x5c = 1 by gdb): slot 6 (empty for the cylinder @1803d7040, the ball's
  @1804c9500 resets its four masks), pending (+0x4f8) cleared, return. Ported; after the material test it can only fire where the
  box was grown (arcs), so no oracle case reaches it yet (gdb on the port: 0 hits in the exit_* cases).
- New arbor-oracle cases: chain_deep / chain_deep2 / chain_deep3 / ball_deep (below the stock's bottom), exit_flat / exit_ball /
  exit_low / exit_ball_low / exit_tools (moves over a floor already cut). mw_arbor_oracle 40 / 40, mw_cut 82 / 82, mw_field 7 / 7,
  mw_mesh 42 / 42, mw_cone 24 / 28 (4 not ported). Recorded with `SKIP_PORTS=1 MW=1 tools/tests/oracle_record.sh` (new MW block).
- Golden: misc sim_compare (BRACKET4 ops 1-6, a 3 mm flat with a 20 mm flute) now removes 3944.65 mm³ (was 3949.42): its
  MCAM_MW_TRACE through tools/peloader --mwv gives 3944.65 too (the material test: moves over floors already cut are no longer
  simulated). Blessed alone. postreg 0/16; op 2/1204 (the baseline area_tool_recalc x2), misc 0 after the bless.

**App** (viewer/verify.c): VfMw holds an MwTool. vf_tool fills mw_la = max(ShoulderLength, flute + 1e-7), mw_sd = the shoulder's
diameter, mw_arb / mw_ad / mw_alen (shank type 0: a cylinder of ArborDiameter, L − ShoulderLength high, L = true_len as it is;
|len| ≤ 1e-6 none; types 1 / 2 or a negative length (also a tool without a true length): −1, our engine). mw_try makes flute, shaft
(the flute's radius from mw_fl to mw_la, box radius mw_sd / 2) and arbor (from mw_la), all cutting (SetDefaults, 10.aa). vf_cut no
longer counts the shank among the parts that keep a move out of the port when it is not collision-checked and the arbor is a
cylinder or none. A rapid whose shaft or arbor reaches the stock goes through our engine (second round); in the others only the flute
can cut, so its collision is the flute's. The trace writes ARBOR / BEHAV / TOOLS lines (replayable by the
oracle and mw_field_cli). verify_test: a side move with an arbor 16 five mm into the top, through the port, volume as mwverifier.dll
(33059.734).

**Not done / next:** the holder (mwHolderDefinition @180372da0 / @1803c3f50, collision tolerance 0) and collision checking of the
shaft / arbor / holder (then the rapid routing above can go), arbors of cones (shank types 1 / 2: the cone port, 10.ag, has open
fitted pieces), the negative arbor, what the conversion does when the shaft constructor fails, the bull, the stock rasterizer.

### 10.ai The holder: what Mastercam sends and how the engine builds it; the collision-checked holder differs (mw-engine-16, 2026-12-20)

**Where Verify's holder comes from** (machsim and mcverify, Ghidra ghidra_machsim / ghidra_bp; dumps in the mw-engine-16 scratch h*.c,
v*.c). The Simulator's stream is produced by mcverify.dll (machsim registers its listener with `SetPtrToModuleWorksListenerFunc`;
mcverify's senders switch on their mode +0x18: 1 / 4 / 5 / 6 to the listener, 2 / 3 / 7 to the text log FUN_180036ff0).
- The op's holder: mcverify FUN_180019400 (per op) fills its +0x1a0 / +0x1a8 from `Cnc::Tool::HolderGetHolder(op +0x11a8)` (mccore
  0x18071ab30: the ASSOC 31 holder record named by op ent +0x1210, `get_assoc_ent_ent_idn(0x1f, ..)`; tp_holder +2 count, +0x20 the
  entries, 0x18 bytes each). FUN_180015bb0 sends them, each value times the unit scale (+0x1368 +0x10), through FUN_18003e4d0 as a
  "Define holder (profile)" message {+0 transparency, +8..+0x18 colour, +0x20 points (x, y, z), +0x28 short count, +0x2a **Offset = 0**}
  (the field names are the log's, FUN_180036ff0). No holder record: it reads a holder profile file under the shared "mill\tools\"
  folder (`get_profile_from_mc`, tolerance 1 in / 25.4 mm, `sort_profile`, `ConvertProfEnts2Ents`) and sends it as "Define holder
  (revolved)" (FUN_18003e640, revolution (0, 0, 1)): another handler, not decoded. FUN_180017220 sends a fixed 10-point profile
  (+0x2b = tool type != 0x4b): not decoded.
- **NOT DECODED, blocks the app**: what the tp_holder entries are. mcverify sends entry k as the point (x, y) = (e[0], e[1]); machsim's
  own fallback from the same record (FUN_18084ac10, used by @18084b6c0 when the op has no holder) reads each entry as {a, b, h}:
  points (b / 2, H) and (a / 2, H + h), walking the entries backwards. The app reads the holder from the TlMgr's TlHolder profile
  (part_tools.c holder_rz), not from the ASSOC 31 record: whether they agree is not known.
- machsim side: mcamConvertors::mwHolderHandler (vtable @180cdf9b0) slot 2 @18018f380 ("UBVS::SetHolderFromProfile numPoints=")
  makes an mwHolderConvertor (vtable @180ce37c0; @18019bf60(this, Offset == 1, +0x2b == 1): +0x20 Offset, +0x38 the second flag, +0x28
  the definition) and its slot 2 @18019ca00 → @18019cd40 builds the definition from the points (lines only; the z is not used):
  consecutive points with |Δ|² ≤ 1e-24 dropped, @18083d0c0 (reversed when the first y is above the last; a last segment with |Δy| ≤
  1e-12 dropped; when |lowest y| and |highest y| are both ≥ 1e-6 (float), shifted by −(the one of smaller magnitude)), @1803c3ef0 +
  @180372a00 (units from machsim's `IsMetric` import). The session's tool call (machsim 0x1801e7f25: mwToolConvertorFromOp slot 1 with
  the convertor's +0x28 holder and its +0x20 Offset byte) → @1801a3e40 → @180837a90(out, op tool, holder, Offset): copy (@1803fa880,
  vtable @180d21758), then @18083cca0(copy, flag, len, 0) → @18083ce80: flag 1 shifts y by len, flag 0 by −(lowest y); @18083ecb0 then
  shifts x by −(lowest x) when that is negative. (flag, len) = (1, TruePhysicalLength) for Offset 1; for Offset 0 (Verify's) (1, TPL −
  op tool +0x298 (OAL)) when that is positive, else (0, −).

**What the engine makes of it** (oracle `HOLDER PTS n x0 y0 ... [XF flag len]`, tools/peloader/mwv_oracle.c make_holder: Mastercam's
convertor and transform called as above, with a fake message; CUTSIMLOG):
- The holder stacks on the arbor: "3x-Holder Cylinder diameter :40 DistToTip:80 Height:25" for the profile (0,0) (20,0) (20,25) (0,25),
  a 50 tool and ARBOR CYL 16 30; with ARBOR NONE DistToTip 50. So the points are (radius, height above the holder's face) and the face
  is at the tool's length plus the arbor's height (= TruePhysicalLength for Mastercam's shank-type-0 arbor, 10.ah).
- The 3-axis factory makes a cylinder of each vertical segment, a cone of each slanted one, nothing of a horizontal one, and skips a
  solid no wider than the widest kept before it in the element (l.844, + 1e-6; a cone counts with its wider end): (0,0) (12,0) (12,10)
  (20,20) (20,30) (0,30) → Cylinder 24 at 50 h 10, Cone 24 → 40 at 60, the Cylinder 40 at 70 skipped.
- Collision-checked, a solid is shrunk by the holder tolerance (engine default 0.004: "diameter 39.992 DistToTip 80.004 Height
  24.992"; Mastercam sets 0, SETF 107). Cylinder branch (factory l.591-600): offset = max(−0.495 h, −0.99 · solid +0x20, −tol);
  diameter + 2 offset, height + 2 offset, DistToTip − offset.
- A profile that starts above 0 (Offset 0 with TPL > OAL, or XF 1 len > 0) makes the engine fall back for the whole tool: "Could not
  use old 3x-intersectors: The tool part profile must start at Y less or equal to 0. Using new general intersectors!" (one-sided
  intersectors with "Sweeper: cylinder (r=20, distToTip=85, height=25)", the arbor too): not ported.
- **Removing material only (BEHAV holder 100000)** the holder cuts as a flat cylinder element: port viewer/mw_cut.c mw_holder_cyls (the
  conversion above, cylinders only; −1 for a kept cone, a profile starting above 0, one that goes down) + MwTool elements of type 4 (one
  MwCyl per cylinder; MW_TOOL_MAXEL 16; rc_el ORs them). **Collision-checked (110010, Mastercam's default) the engine differs even with
  tolerance 0**: a move only the holder reaches returns CUT rc 0 (the unchecked holder: 1), a plunge's holder end disk is stamped (5025
  nails; unchecked: not, as the port), an arc's holder nails differ (8796; 75.006 against 75). Lead: @1800ff580 reads the element
  record's flags +0x8e (trace), +0x91, +0x92 / +0x93 (with +0x92 set and the move drilling along the axis (@1802504d0) or the element
  type 1, FUN_180269370 → FUN_18032ddd0 on the element's intersection structure; uVar14 = +0x93 || (+0x92 && ...) || callback +8 goes to
  the intersector call) and param_4[0x13], a nail callback (mwvNailCallbackCaller / mwvNailCallbackDoNothing): the collision report's
  hook. That is step 2 (collision checking).
- tools/tests/mw_holder_oracle.sh: 21 cases × (unchecked, checked): **35 of 42 identical**; KNOWN plunge_c / only_holder_box_c /
  arc_c (the checked path), inch / inch_c (nails identical before and after VOLUME, the VOLUME value differs: 8.674 against 8.636; not
  decoded, the engine's volume is not a sum of the dumped nails there), NOT PORTED cone_skip(_c) (a holder cone). Every earlier MW
  oracle unchanged (mw_cut 82 / 82, mw_arbor 40 / 40, mw_field 7 / 7, mw_mesh 42 / 42, mw_cone 24 / 28).

**App: unchanged** (verify.c does not call mw_holder_cyls; moves whose holder reaches the stock still go through our engine). Before
the app can send them: (1) which holder Mastercam sends (the ASSOC 31 tp_holder entries' meaning; the "mill\tools" fallback and the
revolved-holder handler); (2) the collision-checked path (the holder is checked by default); (3) holder cones (the cone port has
fitted pieces, 10.ag); (4) TPL > OAL → the general intersectors.

**Next (mw-engine-17):** decode the checked element path (@1800ff580 flags, FUN_18032ddd0, the nail callback, the CUT result), with
mw_holder_oracle's _c cases; it is also step 2's collision report (the callback is what the report reads). Then the ASSOC 31 holder
record (mcam_load: record type 31; tp_holder layout from mccore HolderGetEnt users, e.g. TlAssembly::CreateNewFromOp) so verify.c can
build Mastercam's holder. Then rapids (the temporary routing in mw_try), the bull, the stock rasterizer.

### 10.aj The collision-checked element path; the collision report's data; the ASSOC 31 holder record (mw-engine-17, 2026-12-20)

**The checked path, decoded and ported for feed moves** (viewer/mw_cut.c `mw_cyl_check` / `mw_tool_check`; Ghidra ghidra_mw, gdb
dumps of the element record at @1800ff580; mw-engine-17 scratch fact.c, ff580.c, f_*.c, gel.sh, gw.sh).
- The element record (@1802b6970): +0x90 removesMaterial, +0x91 box-test variant (0 = the material test), +0x92 isCollisionChecked,
  +0x93 = (settings +0x378 && ctx +0x58) == 0 (0 in the Verifier), +0x94 the NEGATIVE collision tolerance, +0x98 the nail callback,
  +0xa0 the move's +0x54 (rapid).
- Per element, @1800809d0: when the element is checked (behaviour[1]) or the move is a rapid (+0x54), @18007f480 "Simulate collision"
  runs with +0x92 = 1 and the tolerance from @1802b6ba0; its result goes to the collision bit, not to materialRemoved. Then, when the
  element removes material and is not "done" (done = settings +0x368 == 0; otherwise the flute of a rapid is cut again),
  @18007fed0 "Simulate cutting". (@18007fdc0, a flute check when ctx +0x34 is set: not hit.)
- Tolerance @1802b6ba0: the element's tolerance from @1802b6d60 (block +0 flute, +4 shaft, +8 arbor, +0xc holder; a rapid of a
  revolved tool: block +0x10, seen −1e-4; a zero-length rapid: FUN_1802b6f00), then max(tol, 1.001 × the trace's chord tolerance) in
  doubles, negated. SETF 99 sets the four; the engine's defaults GETF 100..108 = 1e-4, 110 (rapid) 1e-6. Mastercam sets
  CollisionTolerance (0.006 in / 0.1524 mm) and HolderCollisionTolerance 0, not the rapid one.
- The factory's shrink (@180339130 cylinder branch l.578): off = max(max(−0.495 h, −0.99 r), ntol); diameter = (float)(2r + 2 off)
  (doubles); DistToTip − off; h + 2 off ≤ 1e-6 drops the solid. The element box (@1800fa600) grows by max(+0x94 + trace tol,
  d·1e-5 − r, d·1e-5 − len / 2) from the PROFILE (not the shrunk solid): mw_cut.c prof_r / prof_z.
- @1800ff580: with +0x92 set and the move drilling along the axis or the element type 1, FUN_180269370 → FUN_18032ddd0 calls slot 2
  (stamp the pending nails) on every intersector of the map, after the box / material tests and the snap and before slot 1 (mw_cut.c:
  the `pre` callback = mw_tool_finish, and `cur = ids` moved after it: the engine sets +0x5d4 inside slot 1). uVar14 (param_5 +0x1c)
  = +0x93 || (+0x92 && !(axes parallel && +0xa0 == 0 && !@1802508d0 along the axis)) || callback +8; @1805bf440 flushes
  (@1805bed10, views = cur) at the end when param_5 +0x1c or +0x14 is set or +0xa0 (removes) is clear (mw_cut.c: a checked move along
  the axis flushes after the move). param_5: +8 = +0x94, +0xc trace tol, +0x10 = +0x24, +0x14 = +0x93, +0x15 / +0x16 axes parallel,
  +0x1c uVar14, +0xa0 removes, +0xa4, +0xa8 = +0x91.
- So 10.ai's three differences: "rc 0" = a checked element's cut is a collision (result 8), not material removed; "the plunge's end
  disk" = the pre-flush and the flush after the move (timing; the final field is the same); 75.006 = the arc intersector of the
  checked holder shrunk by 1.001 × the arc tolerance 0.006 at holder tolerance 0.
- Results: @1800fb860 bit0 "Intersected", bit1 "buffered". Cut (slot 126) returns materialRemoved = bit0 over the elements NOT
  checked; GetVerificationResult (slot 132 → engine +0x230) = OR of 1 << (type − 1) over the checked elements that intersected (1
  flute, 2 shaft, 4 arbor, 8 holder): MwTool.coll.
- Oracle: mwv_oracle `VRES` (CUT / ARC print "CUT rc result"), `RAPID n` (SetRapidMode, slot 150), SIM prints the buffered entries
  ("SIMRES result removed move tool"). mw_field_cli: BEHAV's checked flags, SETF 99 / 101 / 103 / 105 / 107, VRES.
  tools/tests/mw_holder_oracle.sh: **53 of 58 identical** (all checked cases; new all_* (every element checked) and tol_* (Mastercam's
  0.1524 / holder 0 and 0.3)); KNOWN inch / inch_c (the VOLUME value, 10.ai), tol_ramp (the unchecked flat ramp's normals on nail rows
  exactly tangent: |dy| = r, not the checked path), NOT PORTED cone_skip(_c). Other MW oracles unchanged.

**What Mastercam's collision report gets** (mwsimstreammanager, ~/mastercam-re/dotnet/mwsimstreammanager/ModuleWorks): Verify cuts
with BufferedCut / BufferedCircularSweepCut and SimulateBufferedCuts; GetBufferedVerificationResults returns 32-byte entries {int
result, bool materialRemoved +4, float moveId +8, int toolId +0xc}; entries of the same moveId are merged and CollisionReported is
raised; MachineSimulation.VerificationHelper_CollisionReported maps the result bits to (Stock, Flute / Shaft / Arbor / Holder) pairs
with (int) moveId; CollisionSummary.StoreCollision keeps per-move-range lists of pairs. RapidMode (slot 150) is set per move from
IsRapidMove; MarkCollidingElementsOnly true. Mill tool BEHAV: flute / shaft / arbor 100000, holder 110010 (only the holder checked;
rapidSuppressed = !CollCheck). So the app's v->hit bits are MwTool.coll (VFE_* = the same bit values).

**Rapids (observed, NOT ported):** in rapid mode every element gets a collision record (tolerance −1e-4, p14 = 1: flushed after each
move); the first rapid also has an extra cut record (+0x93 = 1) per element from the FUN_1802b1d30 split path; the flute is cut again
by @18007fed0; a flute in material in a rapid: "CUT rc 1 result 1".

**The ASSOC 31 holder record (decoded; not wired):**
- The op names it at op ent +0x1210 (= TpOp +0x11a8; a 64-bit field, the holder's ent_idn; mcam_saveops.c zeroes it in new parts).
  tramming-rod.mcx-9: ops 118 / 153 → 129, 161 / 171 → 141 (and a third record, 134).
- mccore HolderGetHolder @18071ab30 → HolderGetEnt @18071aaf0 (`get_assoc_ent_ent_idn(0x1f, ..)`); tp_holder = the record body
  (ent +0x68, 0x30 bytes): +0 short 3n, +2 short n, +4 short, +6 short lib-name length + 1, +8 short name length + 1, +0x10 / +0x18 /
  +0x20 pointers (lib, name, entries; stale in the file), then in the file the n entries (3 doubles) from body +0x30, then the lib path
  and the name (tramming-rod 129: n 12, "C:\Users\Public\Documents\shared mcamx9\mill\Tools\BT30-mm.tooldb", "BB2C3-...").
  TlHolder::SetFromOldHolder @18072af70 / SetToOldHolder @18072b390 copy the entries as 24-byte triples.
- **The entries are sections {a, b, h}** (settles 10.ai's question): mcverify FUN_18003e4d0 (the sender FUN_180015bb0 calls) converts
  them with **FUN_1800065d0** before the "Define holder (profile)" message: count = n + 3 + the joins where entry i's b ≠ entry i+1's a;
  walking from the last entry: (0, 0), (b/2, 0), (a/2, h) for the last; for each earlier i, (b_i/2, Z) when b_i ≠ a_{i+1}, then Z += h_i
  and (a_i/2, Z); last (0, Z_total). So a = the diameter at the section's top, b at its bottom, entry 0 at the spindle, z up from the
  holder's face — machsim's own fallback FUN_18084ac10 reads them the same. tramming-rod 129 (BT30, mm): (42.95, 46.0, 1.524) ...
  (31.877, 21.717, 2.718).
- The unit scale (VerifyTool +0x1368 +0x10): 1.0 from the constructor (FUN_18002d460 → FUN_18002d7e0); where it is set otherwise
  was not found (no write in mcverify's decompile): the record's values are in the part's units, so 1 when Verify runs in them.
- Not compared: the app's holder_rz (part_tools.c, the TlMgr's TlHolder profile) against these records.

**Left for the app (mw-engine-18):** keep the ASSOC 31 bodies in the loader (a list like McLtl, or a new file's parser called from
mcam_load.c as mcam_fixture_parse is) with a read-only accessor by op; a holder per op (cui_verify caches VfTool per tool: the holder
must follow the op); build it with FUN_1800065d0's conversion → mw_holder_cyls, mw_tool_check(holder, Mastercam's 0) when VFE_HOLDER is
checked, and v->hit |= MwTool.coll; ops without a record: the "mill\tools\" revolved holder (not decoded) → our engine. Then holder
cones, TPL > OAL (general intersectors), the inch VOLUME, rapids through the port, the bull, the stock rasterizer.

### 10.ak The op's holder in the app (mw-engine-18, 2026-12-20)

- **Loader**: ASSOC 31 bodies are kept as read (mcam_load.h `hold`, mcam_load.c next to the fixture records; mcam_take_mgroup leaves
  them with DST's ops). **viewer/mcam_holder.c** `mcam_op_holder(f, op_index, sec, max, &idn)`: the op raw +0x1210 (64 bits) → the
  record → its n sections (tp_holder +2, +0 = 3n checked; body +0x30). Only cui_verify.c uses it (Makefile CORE_C / CMake CORE_C).
- **Conversion**: mw_cut.c `mw_holder_profile` = mcverify FUN_1800065d0 (10.aj). Unit scale 1 (VerifyTool constructor FUN_18002d7e0:
  +0x10 = 1.0; no other writer found).
- **verify.c** `vf_tool_holder(VfTool, sec, n, idn)` (cui_verify vf_apply calls it before each cut: VfTool is cached per tool number,
  the holder follows the op; rebuilt only when the record changes): profile → mw_holder_cyls with Offset 0's transform ((1, TPL − OAL)
  when positive, else (0, −)) from base = mw_la + the arbor's height → `mw_hold` cylinders, or −1 (no record, a cone kept, TPL > OAL,
  a profile going down). mw_try adds them as MW_EL_HOLDER elements (removing material, mw_tool_check tolerance 0 = Mastercam's
  HolderCollisionTolerance) **only when the holder is collision-checked** (v->check & VFE_HOLDER; Mastercam's default 110010): what
  Mastercam's engine gets with holder checking off is not decoded, so then the holder stays with our engine as before. The intersector
  key includes the holder. `v->hit |= MwTool.coll & VFE_HOLDER` (the Collision Report). A rapid whose holder reaches the stock → our
  engine (rapids not ported). vf_cut's stamp filter skips the holder part when the port has it. MCAM_MW_TRACE writes HOLDER PTS ... XF
  and SETF 107 0 (after TOOLS, as mw_holder_oracle's headers).
- verify_test: "holder record {50, 50, 20}": a side move with the holder 1 mm in = mwverifier.dll (VOLUME 45045.781, "CUT rc 1
  result 8"); a holder with a cone → −1.
- **The app's holder profile against the records**: tramming-rod.mcx-9's three ASSOC 31 records (129, 134, 141) converted by
  FUN_1800065d0 are identical (19 points, max difference 0) to the TlMgr TlHolder "B2C3-0020" profile part_tools.c reads (scratch
  hcmp.py; tlmgr_parse.py's dump truncates long lines at 1500 characters: an untruncated copy was used).
- Test parts (local/test-parts, 353 ASSOC 31 records): 140 cylinders only (through the port now when checked), 213 with a cone section,
  in every one of them the lowest section → our engine until holder cones are ported (step 3).

**Left:** step 3 (holder cones: the cone port mw_cone.c has fitted pieces and stays out of the app; TPL > OAL general intersectors;
the inch VOLUME), step 4 (rapids: 10.aj's observations; the bull; the stock rasterizer); checked shaft / arbor through the port
(Mastercam's CollisionTolerance by units, 10.af; the app routes checked shoulder / shank to our engine); ops without a record (the
"mill\tools\" revolved holder).

### 10.al The shaft cone's faces decoded for moves in the plane (mw-engine-19, 2026-12-20; viewer/mw_cone.c, tests only)

Decode tools of this round (scratch mw19, not committed): gq.sh CASE OUT GDBCMDS (the oracle under gdb with breakpoint commands), d1.c ..
d6.c (DecompDeep dumps of the functions below), dis1.txt (@1805c87e0), dis2.txt (@1805c9000's start).

**The cone (mwvCone, the sweeper's +0x1d84).** The sweeper constructor @180530d70 calls @1805c6240(cone, bottom r, top r, height)
-> @1805c66f0: +0 inverted (rt < rb), +0x48 / +0x4c the small / large radius, +0x50 h, +0x58 k = |rt - rb| / h (3e38 when h is 0),
+0x5c / +0x60 = dr / L, h / L with L = sqrtf(h^2 + dr^2), +0x54 the bottom -> apex distance = rb / k when |rb| < |k|, else
1 / (k / rb) (3e38 when k / rb is within 1e-5 of 0). +4 bottom, +0x10 top = bottom + axis h (@18054a250), +0x1c the axis, frame
+0x64 (@1805c6840 / @1805c6100: (0, 1, 0, 1) for +Z) and the apex at +0x74 = bottom - +0x54 axis (@1805c6640). mw_cone_init uses
these (the 10.ag closed forms are gone); h = zt - zb (the factory's height for a shaft is not decoded: the oracle's TOOLS lengths).

**The side planes (no fitted sign any more).** Slot 3 @180542df0 -> @1805c7d40 picks by the move struct's flags (+0x48 d parallel
to the axis, +0x49 d perpendicular to it, +0x4a d . a > 0): a move in the plane -> @1805c8e00 -> @1805c87e0 (disassembly: m = a x d
as (d2 a1 - d1 a2, d0 a2 - d2 a0, d1 a0 - d0 a1); B0 = bottom + rb m, B1 = bottom - rb m (as -(m rb) + b), T0 / T1 the same with rt
and the top) -> @1805c8130: plane 1 through T0 with n = (-d) x (T0 - B0), plane 2 through T1 with d x (T1 - B1) (each over
(float)sqrt((double)...) in the dumped order), border @1805d9840 (only when n.z <= 0) -> @1805d9670 (the quadrilateral B, T, T + v,
B + v; degenerate when the shortest edge^2 < 1e-10 x the largest |p|^2; edge order by the cross product) of line segments @180552100
(+0x3c dx / dy, +0x38 horizontal, +0x39 = dy >= 0, rows @18054d690 = row_lo / row_hi of the ends, +0x18 0) whose slot 1 @180552200
clips hi to col_hi(x) when +0x39 == +0x18, else lo to col_lo(x). @18053e8c0 draws plane 2 first, through @180549d10 (+0x23 skip,
+0x22 horizontal) -> @180550aa0 (the normal turned up: the -0 of 10.ag is the negated +0) -> @1804fe680 (rows clipped to [-1, ny -
1], each row's interval list from (INT_MIN, INT_MAX], @180373650 empty, clipped to [-1, nx - 1]). The other @1805c7d40 branches
(@1805c8ae0 for ramps via @1805c7650 / @1805c8700 with @1805c6330's interval and the generator points @1805c68a0 / @1805c6960;
@1805c8d20 for d along the axis) are dumped (d1.c), not ported.

**The half rings (start / end faces).** @1805ca8f0: @1805c6330(cone, -Z projection) = the full circle (parallel, opposite); then
@1805c6330(cone, move) (port move_ivl: the move turned into the cone frame by @18048a960, by (-cx, cy) through @18048ac80; b = z / y;
f6 = k b, c = sqrt(1 - f6^2); the interval (-c f8 + f9 f6, f8 f6 + c f9) -> (f8 c + f9 f6, f8 f6 - f9 c), @1805cc150), reversed
(@1805ccce0 -> @1805cc0d0), intersected with the full circle (@1805cca20: the other one), split at (0, 1) / (0, -1) by @1805ccdf0
(in_ivl = @1805d93d0, tolerance 1e-5; compaction as dumped), each piece -> @1805c9000 (upright cone: the axis' z > 0, no swap):
the generator ends (@1805c68a0 / @1805c6960 with h = r / k) relative to the circle centres, the lines (bottom a -> top a) and (top b
-> bottom b), the inner arc (rb, inverted by slot 3) and the outer arc (rt) @1805c4f90 (direction (0, 1), rows @1805c5660 with the
circle's bottom / top from @1805d8c00 when inside the arc); "lines crossing" -> @1805c9510 (whole ring, not taken). The rasterizer
@1804fde70 = @1804fe680's loop with the composite slot 1 @1805c9930 (line, line, inner arc, outer arc) and @1804f9490 per interval.
Arc slot 1 @1805c54c0 <- @1805c4900 (@1805c4c40 / @1805c47f0: the circle's crossings of the row in the arc's frame; a crossing
counts when inside the arc (@1805d93d0, tolerance 0); the tangent case by the ends): one crossing = a bound (side by +0x18), two =
bounds (outer) or the hole @1805c5850 (inner). The end face at the finish (@18053f300) is the same with -d. Port: cone_side /
cone_piece / arc_apply / row_*; +0x4c of an arc (read by @1805c4900 only when both ends have the same y) is not written by the
constructor: taken as 0 (not seen set). MWCONE_OLD=1 restores the 10.ag half-plane emulation for X / Y moves (a check: identical).

**Oracle**: mw_cone_oracle 24 of 28 identical (all the X / Y / vertical / turn cases now through the decoded faces); cases_diag
differs at one nail (66, 36: oracle 18 with the shaft's word, ours the flute's 20) -> the horizontal disks are needed there: the
start's bottom disk (@180542080 for +0x1548: @18033e280 at offset +0x1550 = 0 -> @1805c5cb0 -> @1805c5b60 -> the full circle
@1805c51b0 (= @1805c4f90 with +0x60 = 1, rows from @1805d8c00) -> @180549d10 horizontal -> @1804fe3d0) and the swept bottom disk
(@18053eda0: @1805c7c60 -> @1805cb6d0(+0x248) built by @1805c8e00 -> @1805c5dc0 (ends: (a x d) r / |a x d| and @1805d8c00's right
perpendicular) -> @1805cbd60 -> @1805cba90: lines @1805cb910 (c + p -> c + v + p for both ends, via @180551fc0 = a line segment with a
side point: NOT dumped), arcs at c and c + v with the same interval, the start's inverted -> drawn by @180549470 -> @18033dda0 ->
@180549d10 -> @1804fe3d0). In the axis cases these disks write nothing (the flute already has the same height); in a diagonal the
flute's border and the disk's differ by a column. Diagonal turns, ramps (cases_ramp, cases_chain, cases_coll) stay -1.

**Handoff (mw-engine-19 -> next).** Commits 90a0d9fd (side planes + constructor), 1119c79d (half rings, diagonals). verify.c does not
call mw_cone.c (unchanged: cone holders, tapered / reduced-neck arbors stay on our engine). Next, in order: (1) dump @180551fc0,
@1804fe3d0 / @1804f96f0 (the horizontal writer is mapped in 10.ag), finish @1805c51b0, port the two bottom disks -> cases_diag;
(2) the turn path @1805caae0 (dumped in v_cone.c; replaces the fitted turn order and the "down drops the last end face" rule);
(3) ramps: @1805c8ae0 / @1805c7650 / @1805c8700 / @1805c8970 and @180549470's swept branches (@180550be0 / @1804fe930 etc.);
(4) arcs with a cone (the holder's arcs: which sweeper? not mapped); only then holder cones through the port in verify.c (and the
tapered arbors), with the cone_skip holder cases. Steps 2-4 of the mw-engine-19 brief (TPL > OAL intersectors, inch VOLUME, rapids,
checked shaft / arbor, "mill\tools\" holder, bull nose, stock rasterizer) not started.

### 10.am The cone's bottom disks and the turn path decoded; the ramp map (mw-engine-20, 2026-12-20; viewer/mw_cone.c, tests only)

Decode tools (scratch mw20, not committed): gq.sh / gh.sh / fn.sh as 10.al; e1.c .. e7.c (DecompDeep / CallerDecomp dumps of the
functions below); g1.gdb .. g3.gdb (breakpoint scripts). New dump kept: ~/mastercam-re/work/mw/v_ramp.c (130 functions, the ramp
closure listed below).

**The move struct** (the sweeper's param, mwvSIVectorDirections.cpp): @18048a180 from v: +0x1c v, +0x28 |v| = (float)sqrt((double)
(x^2 + y^2 + z^2)), +0 d = v / |v| (each component; 0 when |v| <= 1e-6) through @180489e40: +0xc / +0x10 d's x, y over sqrtf(y^2 +
x^2) ((0, 0) when vertical), flags @18048afb0 (+0x14 |y| <= 1e-6, +0x15 |x| <= 1e-6 (DAT_180e584e0 = 1e-6), +0x16 both, +0x17 |z| <=
1e-5, +0x18 z > 0), v's components zeroed where the flag is set; +0x2c the tool axis (same 0x1c-byte direction struct), @18054df20:
+0x49 |d . a| <= 1e-5 (sum a1 d1 + a0 d0 + a2 d2), else +0x4a d . a > 0; +0x48 |d x a|^2 < 9.9999994e-11. @18054dad0 = the move
reversed (@18048a550: d, its x / y, v negated, flags of the negated d); @18054db70 = the axis reversed (the flipped tool).
mw_cone.h MwConeMove.

**The bottom disks** (the sweeper's +0x1548 = bottom, offset +8 = 0 from the part frame +0x1e04 at the cone's bottom; +0x1960 = top,
offset 5 (h), flipped frame: never drawn for an upright cone since @1805c5b60 needs the frame axis' z > 0; gdb g1.gdb: radius +0xb0 =
5 / 7):
- start (@180542080 -> @1805c5cb0(.., param 1): drawn unless the move goes down -> @1805c5b60 -> @1805c51b0: the full circle,
  radius r, e = axis z r, direction -(axis xy or (0, 1)) = (-0, -1), ends +-r across, +0x60 = 1, rows from @1805d8c00's two
  extremes (@18054d690 grid rows)) -> @180549d10 (+0x22: horizontal @180550a90, height = frame z) -> @1804fe3d0 (rows clipped to
  [-1, ny - 1]; per row (INT_MIN, INT_MAX], the borders' slot 1, @180373650 empty test, clip to nx - 1 / -1) -> @1804f96f0 ->
  @180528d00 (z constant, nail written when h > z and z finite, normal (0, 0, 1), ids @1804d2330).
- swept (slot 3: @1805c8e00 -> @1805c5dc0(+0x248, bottom point, move, +0x48 = rb): skipped (+0x1d1) for a vertical or null move;
  P1 / P2 from @1805d8c00(d's x / y, r, |a.z| r, -(axis xy) or (0, 1)), then the one on the side of m.z: m = a x d, s = r / (float)
  sqrt((double)|m|^2), P1 = s m if m.z s <= 0 else P2 = -s m; @1805cbd60 swaps them for a move going down; @1805cba90: nothing when
  the ends are within 1e-6, else lines @1805cb910 (c + e1 -> c + v + e1 with c + e2 as the inner side, and c + e2 -> c + v + e2;
  line segments with a side point @180551fc0: normal (b.y - a.y, -(b.x - a.x)) turned to the side point, +0x39 = its x >= 0), arcs
  @1805c4f90 at c and c + v from e1 to e2 (swapped for an axis pointing down), direction @18048af80(axis) = (0, 1), the one at c
  inverted unless the move goes down (flipped again for a down axis)) -> drawn by @18053eda0 (+0x18: @1805c7c60, height = the
  bottom point's z) -> @180549470 (|d . a| <= 0.0009: @18033dda0 + @180549d10 horizontal) -> @1804fe3d0. The top disk (+2000,
  @1805c7d00, the axis flipped) has coincident ends for a move in the plane (empty).
- at a turn (@180541f50 -> @1805c5c40(.., last move reversed, new move, 0, 1)): drawn only when the last move went down and the new
  one does not; at the finish (@18053f300): @1805c5cb0(.., the last move reversed, 0): drawn when the last move went down.
- The ellipse arc's +0x4c (read by @1805c4900 when both ends have the same y): the constructor @1805c4790 writes 0 and @1805c4f90
  leaves it (the copy constructor @1805362f0 copies it): 0 confirmed.

**The turn path** (slot 2 @1805405b0 when +0x1e2c is set, i.e. no finish since the last move): @1805caae0: C = @1805c6330 with the
-Z projection (full), A = rev(@1805c6330(the last move reversed)), B = rev(@1805c6330(the new move)) (@1805ccce0: full <-> empty,
else b -> a), @1805cc6c0: X1, X2 = A ∩ B (@1805cca20: a full one gives the other; else @1805d8ff0 in place, tolerance 1e-5, pieces
empty when their ends are within 1e-5), then C ∩ X1 / C ∩ X2 into up to three intervals; each through @1805ca2f0 into the five face
slots (+8, +0x200, +0x3f8 for the intervals; the split pieces 2 / 3 of @1805ccdf0 into +0x5f0 / +0x7e8 when those are free (rows
non-empty = taken), else a warning; a full interval -> the whole ring @1805c9510), drawn in slot order by @180542330. @1805c6330:
a move along the axis (+0x48) -> full unless it goes up (a cone of no height: the reverse). The whole ring @1805c9510: no lines, the
bottom circle (radius +0x48, inverted) and the top one (+0x4c) as @1805c51b0 full circles with direction (0, 1), e = |axis z| r;
also what @1805c9000 does when the generator lines cross. **Ids:** slot 2 draws with the intersector's previous ids, slot 3 with the
new: gdb (g2.gdb) at @180548820 / @180528d00 / @18052a060 reads the writer's (**(sweeper + 0x1e80 + 0x128)) +0x38: move 0 for the
corner face of move 1 in a turn, move 1 for its planes and swept disk, and move 1 for its start face after a finish (as mw_cut.c's
views @1805bf3f0 / @1805bf3a0: prev = cur after a finish). Where the sweeper's caller switches them is not decoded; the port draws
slot 2 of a turn with the last move's ids.

Port (viewer/mw_cone.c): the fitted pieces are gone (the turn order, "down from the last end drops its face", the half-plane ring
emulation cone_ring and MWCONE_OLD); the start face, the finish and the turn all go through the slots. mw_cone_linear: a ramp
(neither perpendicular nor parallel to the axis) returns -1.

**Oracle:** mw_cone_oracle 34 of 37 identical (new: diag_neg, diag_odd, diag_steep, plunge_diag_gap, turn_diag, turn_diag2,
turn_acute, turn_retract_x, turn_diag_plunge); cases_ramp, cases_chain, cases_coll (all have a ramp) not ported. Other MW oracles
unchanged (cut 82/82, arbor 40/40, field 7/7, mesh 42/42, holder 53/58). The app does not call mw_cone.c (unchanged).

**The ramp map** (gdb g3.gdb on ramp X (10 15 15 -> 30 15 11), diagonal (10 8 15 -> 30 22 11), Y (20 5 15 -> 20 25 11)):
slot 2 as for any move (start face from @1805ca8f0 with the ramp's interval — move_ivl's b != 0 branch — and the start disk: not
drawn for a ramp going down); slot 3 @1805c7d40 -> @1805c8ae0 (mwvSIConeSweepProjection.cpp): @1805c7650 (the bottom cap seen along
the move: @1805d98c0 / @1805d9fa0 / @1805d9a60 / @1805d9950 / @1805cc560, with the move's interval @1805c6330; four cap intervals),
@1805c8700 (the side planes from the interval's generator points @1805c68a0 / @1805c6960 -> @1805c8130, as in the plane), then
four @1805c8970 (+0x248 bottom cap rb, +0x420 / +0x5f8 / +2000 top caps rt; frame @1805c60c0; ends from the cap interval ->
@1805cba90; one of them empty in all three traces: 3 @1805cba90 calls). Drawn: @18053e8c0 (the two planes +0xa04 / +0x9dc through
@180549d10, the caps @1805c7c00 / @1805c7c30 through @180549470) and @18053eda0 (+0x248 / +2000 through @180549470). @180549470 with
|d . a| > 0.0009 takes a swept-cap surface by the move: X ramp (+0x14 set, |v.xy|^2 / dx^2 >= 2) @180551250 -> @1804fd750; Y ramp
(+0x15) @180551720 -> @180500a20; diagonal @180550be0 (+@180551040) -> @1804fe930 -> @1804f9950 (the diagonal's caps write through
the plane writer @18052a060: 62 calls against 8 for the X ramp; the X / Y variants' writers are not identified yet). Small ramps
(|v.xy|^2 / d^2 < 2) take the general @180550be0 path too.

**Handoff (mw-engine-20 -> next).** Commits 9101c4c4 (bottom disks), 956fcb01 (turn path). Next, in order (the brief's): (3) ramps:
port the mwvSIConeSweepProjection intervals (@1805c7650 and its callees), the general side planes @1805c8130 from generator points
(side_planes inlines @1805c87e0's), the four caps @1805c8970, and the three swept-cap surfaces with their rasterizers / writers
(@180550be0 / @1804fe930 / @1804f9950; @180551250 / @1804fd750; @180551720 / @180500a20) — all in v_ramp.c; cases: cases_ramp /
chain / coll plus ramps along -X / -Y, up, diagonal, short (< 2 cells); (4) arcs with a cone (the sweeper for an arc move: not
mapped; MwCyl's arcs go through mw_cyl_arc, the cone sweeper's arc slot is unknown); (5) only then cone holders and shank types
1 / 2 through the port (user decision 2026-12-20: no op-by-op partial routing; cone_skip holder cases, tramming-rod's holder);
(6) 10.ak's remaining list.

### 10.an The cone's ramps, the checked shaft, the id switch and arcs (mw-engine-21, 2026-12-20; viewer/mw_cone.c, tests only)

Decode tools (scratch mw21, not committed): gq.sh / gh.sh / fn.sh as 10.al (gq.sh's filter also keeps "#" lines), fdef.sh (F / G:
print one function of v_ramp.c / another dump), vt.py (vtable slots from the DLL's bytes), h1.c (@180530d70), h2.c (the border swap
slots), h3.c (@1804bc150), g*.gdb. Dump kept: ~/mastercam-re/work/mw/v_ramp.c (10.am).

**Slot 3 for a ramp** (@1805c7d40 -> @1805c8ae0, mwvSIConeSweepProjection.cpp), port `ramp_sweep`:
- @1805c7650 `ramp_ivls`: the bottom circle's projection along the move (@1805d98c0: +0 centre, +0xc centre + v, +0x18 the move,
  +0x64 the move in the cone frame turned by (-b.x, b.y) (@18054dd00 / @18054de10), +0xb4 |z| <= 1e-5, +0xb8 b, +0xc0 y / z, +0xc4
  the frame @1805c6100 / @1805c60c0); @1805d9a60 its visible half (empty for a vertical move), @1805d9950(.., 1, 0) the half the move
  faces ((-1, 0) -> (1, -0) unless the move goes down, turned by b: @1805ccd60), @1805cc560 their intersection (@1805d8ff0 tol 1e-5,
  then @1805cc300: b = -a when -a0 b1 + a1 b0 <= 1e-5). With I0 = @1805c6330(move): not up -> o8 = rev(I0) ∩ vis (@1805cca20; a
  second piece is the DLL's "BottomCap .. 2 circle-intervals" warning), (o5, o6) = I0 ∩ vis; up -> o8 = I0 ∩ vis, (o5, o6) = rev(I0)
  ∩ vis; o7 = (rev(half), @1805cc2a0 = copy + @1805cc300) ∩ vis.
- @1805c8700 / @1805c8130 `gen_planes`: B0 / B1 = @1805c68a0 at I0's a / b, T0 / T1 = @1805c6960 (none when I0 is empty or full);
  planes as in the plane (10.al) with the move struct's d and v.
- @1805c8970 `ramp_cap`: the caps +0x248 (bottom, rb, o8), +0x420 (top, rt, o5), +0x5f8 (top, o6), +2000 (top, o7): ends r a / r b
  turned by the cone frame +0x64 -> @1805cba90 `cap_make` (lines @1805cb910 / @180551fc0, arcs @1805c4f90 with the inversion of
  10.am; empty (+0x1d1) when the ends meet or the interval is empty; a horizontal axis @1805c50f0: -1).
- Drawn (@180542df0: @1805c7d40, @18053e8c0, @18053eda0): the planes +0xa04 then +0x9dc, +0x420 / +0x5f8 at the top point with the
  sweeper's +0x1d80, then (+0x18 / +0x19 = 1: the constructor @180530d70's params 4 / 5) +0x248 at the bottom with +0x1d78 and +2000 at
  the top with the axis flipped (@18054db70 `mv_flip`) and +0x1d7c. **@180530d70 (h1.c):** +0x1d78 = the solid's [3] (bottom radius),
  +0x1d7c = [4] (top radius), +0x1d80 = [0]; the factory @180339130 (l.284-414) fills [0] = max(rb, rt), [1] DistToTip - offset,
  [2] height, so +0x1d80 = the larger radius (rt for the shaft).
- @180549470 `cap_draw` (|d . a| > 0.0009, not along the axis): X (+0x14 and |v.xy|^2 / dx^2 >= 2): @180551250 -> @1804fd750 (per
  row: the circle's left point, the height there, the row's normal; `swc_row`) -> @1804f9230 -> @180520e60 (z linear along the
  row: groups of 4 z = +0x94 + (x - +0x8c)(+0xa4 +0x2c), the rest ((x - +0x8c) +0xa4) +0x2c + +0x94; normal +0x98 .. +0xa0); Y
  (+0x15, |v.xy|^2 / dy^2 >= 2): @180551720 = the same constructor with x / y swapped (point, axis, its xy, d, its xy), the face's
  borders swapped by @180377b20 (slot 5: line @1805522d0, arc @1805c5a00; their slot 1 with the swap flag: @1805523d0 / @180552450
  on the y grid; rows @18054d690(.., 1) on the x grid), @180500a20 over the columns -> @1804f9360 -> @180522250 (= @180520e60 with the
  nail (column, row) and the normal's x / y swapped); else the diagonal @180550be0 (the same fields; +0x84 = +0x80 <= 0: no write)
  -> @1804fe930 -> @1804f9950 -> @18052b380 (per nail the lower root of the swept circle's quadratic: the scalar tail's sums and the
  4-wide path's (B and the constant term associate differently), `swc_diag_nail`). The writer struct (*(+0x1e80 + 0x128)): +0x10 ..
  the x scaling (+0x14 dx, +0x1c x0), +0x20 .. the y scaling (+0x24 dy, +0x2c y0, +0x30 / +0x34 interleave 1 / 0), +0x38 ny, +0x3c dy,
  +0x48 .. +0x54 the scanner's x / y range (gdb: the move's box in x, the whole field in y: the faces lie inside; the port clips to
  the field). Lanes as the cone's (gdb at the writers: (lo + 1) d + origin, {0, d, 2 d, 3 d}, step 4 d).
- **Not compared with the disassembly:** @18052b380's 4-wide normal block (decompiled as a jumble): the port uses the scalar formula
  with the 4-wide branch test +0x54 <= 0 (the scalar: < 0). The diagonal cases with cap writes (ramp_steep_diag 99 nails,
  ramp_short_diag 17, ramp_coll_diag 1) match.
- **The collision-checked shaft** (`mw_cone_check`, the CLI applies it at the first CUT / ARC when BEHAV checks the shaft): @180339130
  l.284-414: offset = max(-0.99 rb, -0.99 rt, h 0.99 -0.5, ntol) with ntol = -max(tol, 1.001 x the trace key's tolerance); radii +
  offset (not below 0), height + 2 offset, the bottom at DistToTip - offset; skipped when the height or the larger diameter is <= 1e-6.
  cases_coll and the new checked cases match.

**The id switch** (asked in 10.am): the 3-axis intersector's linear move @1804bc150 (h3.c; gdb watchpoint on the writer's +0x38
in a turn: pc 0x1804bc326) sets param_1 +0x1f0 (the writer's ids) to the move's (param_7) after every sweeper's slot 2 and before
slot 3; when the move does not continue the last one (param_6 = 1, gdb) also at the top, before @18048bd50 (each sweeper's slot 1:
for the cone @18053d9e0, the start frame and +0x1e2c = 0, nothing drawn). So slot 2 of a turn draws with the last move's ids (as the
port did). The slot 4 finishes run there when param_5 +0x1c / +0x14 is set or +0xa0 is 0.

**Arcs with a cone** (gdb g7.gdb on arc1.case): an arc's chords go to another intersector (the trace key's, 10.ae) with its own cone
sweeper (another address, its own +0x1e2c: the chords chain as turns), the chords' ids = the arc's move number; its finish (slot 4)
only when the engine finishes every intersector (VOLUME), the arcs' one first in these cases (the map's order, mw_cyl_finish). Port:
`mw_cone_chord` (the arc child MwCone, shrunk with the chords' tolerance when checked), MwCyl `chord_hook` / `fin_hook` / `hook_u`
(mw_cut.h; NULL in the app: unchanged) so the cone runs as a sweeper of the flute's intersectors in the CLI. The factory makes a new
intersector per solid (@1804bbcc0 + @180339040 adds the sweeper to its +0xa8 list): what that means for the holder's solids (one
intersector each, as MwTool's elements) is to be checked when the holder cones are wired.

**Oracle:** mw_cone_oracle 66 of 66 identical (new: 21 ramp cases incl. -X / -Y / up / diagonal / short / steep / shallow / odd grid /
chained / checked / inch, and 8 arc cases incl. ccw / continuing / full / helix / spiral / checked / inch); the X / Y / diagonal cap
writers write nails in ramp_steep (X 28), ramp_yup (Y 65), ramp_steep_diag (D 99), ramp_short_diag (17), ramp_coll_diag (1). Other MW
oracles unchanged (cut 82/82, arbor 40/40, field 7/7, mesh 42/42, holder 53/58).

**Handoff (mw-engine-21 -> next).** Commits 3a9eda07 (ramps, checked shaft), 41b1a715 (arcs, id switch). verify.c still does not call
mw_cone.c. Next, in order: (4) cone holders and tapered / reduced-neck arbors (shank types 1 / 2, @18040f1f0) through the port:
mw_holder_cyls must hand over cone sections (the factory keeps a solid only when its wider end is wider than the widest kept before
it, l.844; one intersector per solid) as MwTool elements backed by MwCone (an element kind whose sweeper is the cone: the MwCyl
intersector part — box test @1800ff580, history number, pending, collision bits, check shrink, arcs — around a cone sweeper; the CLI's
hook model is the pattern); inverted cones (rt < rb: the constructor's +0 flag, @1805c66f0) are not ported in mw_cone.c and
tapered arbors / reduced necks may have them; cases: the holder oracle's cone_skip / cone_skip_c, tramming-rod's holder against
mwverifier.dll; (5) 10.ak's remaining list (TPL > OAL intersectors, inch VOLUME, rapids, checked shaft / arbor in the app, the
"mill\tools\" revolved holder, bull nose, stock rasterizer).

### 10.ao Handoff for step 4 (mw-engine-22, 2026-12-20; from 0fbf538b, master merged: nothing new)

**Decision (coordinator, 2026-12-20): follow the DLL's structure.** Each intersector holds a list of sweepers (@180339040 adds a sweeper
to the intersector's +0xa8 list; @1804bc150 runs slots 2 / 3 / 4 of every sweeper on that list per move, 10.an). The current CLI
hooks (MwCyl chord_hook / fin_hook) are an interim stand-in for one cone; replace them with a sweeper list in the intersector, not a
new MwTool element kind. Planned shape: the MwCyl intersector part (box test @1800ff580, history number, pending, collision bits,
check shrink, the arcs' child intersector per trace key) keeps a list of sweepers (the flute's cylinder/ball kernels and MwCone);
mw_cone.c's MwCone.arc child goes away (the arcs' intersector's own list holds its cone).

**To decode first:** whether each holder solid gets its own intersector (factory @180339130 with @1804bbcc0 / @180339040: one
intersector per solid, or one per tool element with several sweepers): gdb on a two-section holder, counting the intersectors made
and which +0xa8 list each sweeper goes to. Then: does a tapered arbor / reduced neck (shank type 1 / 2, profile @18040f1f0) produce
inverted cones (rt < rb; the constructor's +0 flag, @1805c66f0)? If so, port @1805c66f0 in mw_cone.c with oracle cases.

**Then, in order:** cone holder sections handed over by mw_holder_cyls (the l.844 rule: a solid kept only when its wider end is wider
than the widest kept before it); shank types 1 / 2 in vf_tool (mw_arb -1 today); verify.c's mw_try routing them through the port;
holder oracle cone_skip / cone_skip_c to identical; tramming-rod's holder against mwverifier.dll; build entries for mw_cone.c in
viewer-qt CMake (CORE_C), viewer/Makefile (cam_cli) and every test script that builds verify.c (grep tools/tests for "verify";
horiz_test.sh / pencil_test.sh compile from a source list: add it there too). Then 10.ak's list. Checks: postreg 0/16, all MW
oracles, regress_par (verify_test lathe_verify_test opdrag misc op stockmodel_ui_test horiz_test pencil_test; baseline op
area_tool_recalc x2); misc golden changes only with per-scene reasons checked against mwverifier.dll.

### 10.ap Cone solids wired in; the chamfer mill; degenerate disks (mw-engine-23, 2026-12-20; from 03ae9a19, master merged: nothing new)

**One intersector per solid** (step 1, answered): the factory @180339130 makes one intersector per kept solid ("Created 3x
intersector" per solid in CUTSIMLOG); a cone gets mwvSolidIntersectorOneSide (@1804bbcc0, 0x398 bytes) with one cone sweeper
(@180539470 -> @180530d70) on its +0xa8 list (@180339040); gdb on a two-cone holder: @180339130 3x, @1804bbcc0 2x, @180339040 2x,
@180539470 2x. A solid is kept only when wider than the widest kept before it (+1e-6).

**The sweeper list** (mw_cut.c MW_ONESIDE: `sw[]`, `nsw`; viewer/mw_cone.c MwCone is the cone sweeper; bf74e6de): OneSide slot 1
@18048bdd0 (chain test, the pending finish, @18048ba40), slot 2 @18048bcc0 finish, slot 4 @1804bc4a0 each sweeper's slot 4, slot 14
@1804bc5e0 the range = the solid's cylinder swept over the move grown by 1e-5 per axis with the block clip @1802f96c0 (an empty range:
each sweeper's slot 1), slot 16 @1804bc150 (slot 1 on a new chain, slot 2, ids, slot 3; a finish when checked along the axis). The
range is the face writer's scanner range (+0x48..+0x54, gdb): MwCone.rg; the rasterizer clips rows to [y0-1, y1-1] and columns with
the list clips @180373510 / @1803735b0 (an interval that starts past the limit is dropped: plane_face fixed). The arcs' intersector
holds its own copies (mw_cone_copy); the CLI hooks and MwCone.arc are gone. A face's top point is the bottom point + the solid's
height (@18054a250), not the solid's top z (1 ulp: tramming-rod's holder; e95ef375).

**In the app** (34e209bf, verify.c): holder sections through mw_holder_solids (cones kept), shank types 1 / 2 as the arbor contour
(10.ah) through mw_profile_solids; inverted cones (narrower on top, @1805c6240 +0) still go to our engine. mw_cone.c is in CMake
CORE_C, viewer/Makefile, verify_test.sh, horiz_test.sh, pencil_test.sh. verify_test: a cone holder record = mwverifier.dll (VOLUME
46847.641, "CUT rc 1 result 8").

**The chamfer mill** (tool type 12; 4002bde9): machsim @1808357b0 case 12 -> mwChamferMill @180377600(this, &tip (op tool +0x3f8, 1e-10
when <= 1e-10), holder, &len (+0x2a0 as it is), &flute (+0x290), arbor, &corner (+0x10), &angle (+0x20), &dia (+8), &radius type (+6),
units): its own shaft @180435e40(dia, flute, or h when flute <= h + 1e-12) with h = (dia/2 - tip/2) / tan(angle deg); then
@180435f50(this, &tip, holder, &flute, arbor, &len, shaft, units) and @180377eb0 (+0x88 corner, +0x90 angle, +0xa0 dia, +0x98 radius
type, the checks @180378040 ..). The factory's cutting edge: "Cone TopDiameter :dia BottomDiameter tip ConeHeight:h DistToTip:0", the
cylinder above skipped (no wider). Oracle: `TOOLCH tip len flute corner angle dia radius_type` (mwv_oracle.c calls @180377600);
tools/tests/mw_chamfer_oracle.sh 23 of 28 identical. Not ported: `short` (flute <= h: the edge's cone is cut at the flute and the
rest is a "3x-Non CuttingEdge" cone "botR=4.5 topR=6 distToTip=3": the split radius is not decoded), `x_deep_c` (a checked shaft of a
chamfer mill shrinks by 1.001 x the chord tolerance 0.006 on a LINE: "Cylinder diameter :9.988 DistToTip:10.006"; an end mill's
line uses 0; where the line's trace tolerance comes from is not decoded). KNOWN `buckle`: a cutting cone's line right after an arc
(probe cases u2 / u5: also tip 2) has the turn's normals 1 ulp off at 4-20 nails near the arc's end (the DLL's previous direction
is the arc's last chord through the quaternion path, 0.999999046; ours exact): to decode in the arcs' intersector / chain handoff.
verify.c: VF_MW_CHAMF when corner 0, radius type 0, 0 <= tip < dia, 0 < angle < 90, flute > h; a move whose collision-checked
holder's box reaches the stock goes to our engine (the line shrink above).

**Degenerate disks:** @180530d70 sets each disk's +0xc (+0x1554 bottom, +0x196c top) = |radius| <= 1e-6, and @180541ec0 draws
nothing then: mw_cone.c bottom_disk / swept_disk skip such a disk (a tip-0 chamfer mill wrote its whole centre row before).

**Per-part table** (app, all ops, seek to the end, MCAM_MW_TRACE; "ours" = moves through our engine; the trace's moves replayed
in tools/peloader --mwv and mw_field_cli. The trace printed TOOLS lengths as floats (15.0000001 -> 15: machsim throws 0x88b, the
shaft longer than the tool): now doubles, %.17g):

| part | port moves | ours | what the ours are |
|---|---|---|---|
| buckle-v12.mcx-9 | 17100 | 3 | 1 drill canned cycle (kind 4, op 7), 2 rapids np 1 (the retracts after it). Replay of the port's moves: DLL VOLUME 5438.81885, port 5438.81836; 240 CUT / ARC results (rc) differ from move ~12 on (short arcs of -4.3 deg: DLL rc 0, port rc 1): to investigate |
| BRACKET4.mcx-9 | 22960 | 121 | T8 type 24 thread mill (88 arcs, 6 lines, 27 rapids; np 2) |
| PCR-RACK-56-9MM.mcam | 0 | 1306 | the stock is a box ("stock: box from Stock Setup"); every tool has TruePhysicalLength 0 (part tools: +0x870 = 0) so the arbor length L - ShoulderLength < 0: mw_arb -1 (10.ah: not decoded); T5 flat 6 has a shoulder 5.7 narrower than the flute (VfTool.simple 0); T1 is a drill (type 3, not converted); 55 drill cycles |
| PCR-RACK-96-10MM-SOLID-ENGRAVED.mcam | 0 | 1248 | the same tools and reasons (56 drill cycles) |

**Next, in order (MW-9 / MW-10):** the arbor of a tool whose TruePhysicalLength is 0 (both PCR racks: what machsim's arbor
@18084a2f0 makes of a negative length and how the engine cuts it, 10.ah's open case), a shoulder narrower than the flute (T5, the
`simple` test is ours: the port's shaft is the flute's cylinder from GetCuttingDepth, 10.ag), drill canned cycles (NCM_DRILL: how mcverify sends a cycle to the engine, then the drill tool
type 3 conversion in @1808357b0 case 3 and its tip cone; the retract rapids after it); the PCR racks part by part (stock from a
solid / STL = the stock rasterizer; the reason mw_try bails before DATAMODEL); the thread mill (type 24, BRACKET4); the chamfer's
`short` split and the line chord tolerance; inverted cones; bull nose; rapids + collision; Compare; then 10.ak's rest (true length >
overall length, inch VOLUME, the "mill\tools\" revolved holder). After each: replay the part's trace in the oracle for the volume.

### 10.aq General intersectors (a tool without a true length); the shared snap map; old tools' pending moves (mw-engine-24, 2026-12-20; from 13981c93, master merged at 535df4c2)

**Why the PCR racks' tools fall back.** With TruePhysicalLength 0 the arbor contour is (AD/2, 0) -> (AD/2, L - SL) with
L - SL < 0. The 3-axis conversion (mwvSolidIntersectorFactory::ConvertTo_3axis_Intersectors @180339130) validates each part's
profile (ToolPartValidator @18070aa20 -> @180709f40 -> mwToolPartProfileValidation, vtable @180acad80, @1806ab470: the cleaned
polyline @1806abb00, its box @180088190; min y > 1e-6 or max y < 1e-6 -> slot 0x40 @1806abcf0 throws 0x870 "The tool part
profile must start at Y less or equal to 0"; min x <= -1e-6 -> 0x871 @1806abcc0; more than 2 points -> slot 0x30 @1806ab720;
@1806ac020 -> slot 0x38 @1806abd20 0x862). The throw (gdb stack: 18033935d -> 18070aab9 -> 180709fa0 -> 1806ab622 ->
1806abd1a) is caught in @1800ff580 ("Could not use old 3x-intersectors ... Using new general intersectors!",
mwvMoveIntersection.cpp:603) and the creator FUN_18033bcd0 falls back to @18033be90 for the WHOLE tool (flute, shaft, arbor).

**General intersectors (ported for +Z, viewer/mw_cut.c mw_tool_add_cylsw / _conesw / _push_sw / _empty, viewer/mw_cone.c).**
Per element a mwvSolidIntersectorOneSide (ctor @1804bbcc0, from 18033bb63) with the sweepers the profile walker
mwvToolContourToSISweepers makes (@18054bf90, per segment: zlo = (float)min(y0, y1), h = (float)max - zlo, rb = max(x0, 0),
rt = max(x1, 0)); classifiers with t = settings +0xa0 (gdb: 9.99999975e-06 at PRECISION 0.2 / 0.5 / 1.3):
@1805c4590 tiny (|rb - rt|^2 + h^2 <= (t - t/10)^2: nothing, mw_sw_tiny), @1805c4460 cylinder -> @18053a100 (r <= 1e-6 skipped:
"Cylinder with diameter=0 skipped") -> mwvCylinderSweeper ctor @180532670 (vtable @180a9b568), @1805c43c0 disk (only for walker
types 1 / 2; 0 here: nothing), else cone @180539470. Meet flags: slot 5 of the new sweeper (bottom exposed) / slot 6 of the
previous (top exposed) = first or gap^2 > 1e-24. A OneSide with several sweepers runs every slot 2, then every slot 3
(@1804bc150; mw_cone_move_ph). gdb (n3): shaft (0,5) (5,5) (7,5.0000001) (7,50) -> cylinder r 7 from 5, 45 high (the shoulder's
own diameter: a narrower shoulder needs nothing special); flute (0,0) (5,0) (5,5) -> cylinder 5; the arbor's element gets no
segment: a OneSide with no sweeper (writes nothing; its box from the profile data). The chamfer mill: the tip's segment tiny, the
edge's cone ("Sweeper: cone (botR=0.5, topR=5, distToTip=0, height=7.79)"), the cylinder above meeting it.
Cylinder sweeper slots: 1 @18053dbe0, 2 @180540a40 (start disk @180542080, turn @180541f50, none: full @180541ec0), 3 @180543db0
(swept disk @18053e580 -> @1805c5d80 -> @1805c5dc0 -> @1805cbd60 -> @1805cba90 cap, drawn by @180549470), 4 @18053fa30; the side
caps (@1805428b0 / @180542780 / @180542810) are swept along the axis -> nothing for +Z; the side planes @1805c7290 have
horizontal normals -> @180549d10 skips them; the top disks use the reversed axis -> never drawn for +Z.
Arcs: the general factory offsets the profile along X by the key's +0xc (@1804c3620 OffsetProfileAlongX, in doubles): an arc's
chords' tolerance (log "cylinder (r=7.0040002" for 7; "cone (botR=0.50400001, topR=5.0040002"). Nails may go below the stock's
bottom (no z clamp; volume can go negative).
**Moves of no length** (after the snap; PCR's 0.0011 mm move): cone slot 2 @1805405b0 -> @1805ca830 (the full ring, -Z
projection, into the slots, @180542330) + @180541ec0 (whole bottom disk); slot 3 @180542df0 draws nothing but keeps the move;
slot 4 @18053f300 the same ring for a pending move of no length. A move continuing the last one draws slot 2 with the last
move's ids (cone and cylinder sweeper).
**The snap map is the element's** (@180329060 with the map @180269ec0(+0x20, element record +0x50), keyed by the element's
uniqueId +0x44): an arc's chords and the lines share it, so the line after an arc starts at the last chord's end (gdb: 82.798996
for 82.7990036). MwCyl.snap_owner. This was the 1-ulp "line after an arc" residual of 10.ap: mw_chamfer buckle / buckle_c now
identical.
**Old tools' pending moves:** SetTool leaves the old tool's intersectors in the map; the volume getter (VOLUME, slot 243) stamps
what they have pending (tramming-rod and BRACKET4: a plunge just before a tool change; the DLL's nails before VOLUME lack it, after
have it). mw_field_cli keeps them (finished at VOLUME, oldest first: the map's order is not decoded), the app keeps them
(VfMw.old; vf_volume_removed peeks them). When Mastercam's other calls (redraw) stamp them is not decoded: the app's display
does not show them (as before).
Oracle: tools/tests/mw_general_oracle.sh 49/49 (flat, narrow / equal shoulder, odd grid, tall, inch, no BEHAV, arbor box, ramps,
arcs, helix, chamfer mills incl. arcs, moves of no length); recorded by oracle_record.sh (MW=1).

**Per-part table** (app 1852eb74+, all ops, seek to the end, MCAM_MW_TRACE; the trace's moves replayed in peloader --mwv and
mw_field_cli, VOLUME then NAILS):

| part | port moves | ours | replay (DLL = port?) | what the ours are |
|---|---|---|---|---|
| buckle-v12.mcx-9 | 17138 | 3 | VOLUME 5209.06494 both; 1 ARC rc differs (move 12, a -4.3 deg arc: DLL 0, port 1; was 240 before the snap map), 1 nail 5e-6 | 1 drill cycle (kind 4, op 7), 2 chamfer rapids np 1 |
| BRACKET4.mcx-9 | 22960 | 121 | VOLUME 10563.1387 both, nails identical | T8 type 24 thread mill (88 arcs, 6 lines, 27 rapids; np 2), 3 chamfer rapids np 1 |
| tramming-rod.mcx-9 | 7818 | 3 | VOLUME 41300.1211 both, nails identical | 3 rapids np 1 (shaft / holder reaching the stock) |
| NAKTO-BRAKE-BRACKET.mcx-9 | 15463 | 0 | VOLUME 26998.0996 both, nails identical | - |
| PCR-RACK-56-9MM.mcam | 1228 | 78 | VOLUME 463669.875 both; 269 nails differ by <= 3.4e-5 in z (ids and normals' sense the same) | 55 drill cycles + 5 rapids of T1 (drill, type 3); 18 rapids of T5 (shaft 5.7 reaching the stock) |
| PCR-RACK-96-10MM-SOLID-ENGRAVED.mcam | 1174 | 74 | VOLUME 342454.75 both; 287 nails <= 3.4e-5 | 56 drill cycles + 2 rapids of T1; 16 rapids of T5 |

The PCR nail residual: the chamfer cone's side planes (@1805c8130 -> @180549d10 -> @180550aa0 -> @1804fe680 / @18052a060) on
short moves in Y; the same in the 3-axis and the general path (one move: CUT 5.639 9.584 -0.3 -> 5.639 10.013 -0.3, PRECISION
0.815625, chamfer 0.5 / 45 / 10: nail (26, 31) DLL 37.9032745, port 37.9032822). gdb: the plane's point and normal are the same
(@180550aa0: pt 0.639 9.584 42.45, n -0.707 0 -0.707), so the row writer @18052a060's lanes (start / step) are the suspect.

**Next, in order:** drill tools and canned cycles (type 3 conversion @1808357b0 case 3, how mcverify sends a cycle; both racks'
T1, buckle op 7); the thread mill (type 24, BRACKET4); the PCR side-plane row residual (@18052a060); buckle's one arc rc; the
chamfer's `short` split and x_deep_c; inverted cones; bull nose; rapids + collision (all the remaining "kind 0 np 1" rapids, and
re-check misc verify_holder_miss / verify_stop_collision); Compare; then 10.ak's rest. The general path for ball / bull tools
(the walker's arc segments) is not ported: mw_try keeps those ours.

### 10.ar Where the racks' TruePhysicalLength 0 came from; narrower shoulders on the 3-axis path (mw-engine-25, 2026-12-20; from 19bae1c9, master merged at 4153e237)

**The 0 was ours (the loader), not Mastercam's.** The PCR racks were written by apprenticeCAM (pcr-sorter make_parts.sh /
build_*.py drive it with MCAMUI_SCRIPT). Our save writes a new tool as its TL_ID record only (mcam_saveops.c "tools": Mastercam's
load adds such a tool itself). On load Mastercam runs TlMgr::Add (mccore 0x73bbd0) -> TlToolMill::CreateNewFromOldTool ->
SetFromOldTool (0x841d00, decomp/mccore_tooladd.c l.10919): +0x7f0 OverallLength = tp_tool +0x298 and, +0x86c (adjusted for
stick-out) clear, +0x870 TruePhysicalLength = that same value. (The .tooldb reader TlToolMill FUN_1807dd800 also sets both from
OverallLength; AdjustLengthForStickout 0x834bf0 moves +0x7f0 into +0x870.) Our loader (mcam_load.c, the TL_ID tp_tool tail) set
the lengths but left true_len 0: fixed (true_len = oal). So in Mastercam the racks' tools take the 3-axis path; the general
intersectors (10.aq) stay ported for a part whose archive does store 0. The writer is right as it is (no edit in the posting
agent's files).
**A narrower shoulder on the 3-axis path** is the flute's cylinder like any other ("Cylinder diameter :6 DistToTip:10 Height:47"
for shoulder 5.7 < 6; three oracle cases, line / plunge+line / arc, nails and VOLUME = the port's): VfTool.mw_narrow lets such a
flat end mill through mw_try when it has no neck and no taper. The racks' T5 has a taper (taper_len 0.362: 6 -> 5.7), so it stays
ours until tapers are decoded (item e: how machsim's shaft @180435e40 / the conversion treat TaperLength).

**Per-part table** (only the racks changed; the other four as in 10.aq):

| part | port moves | ours | replay (DLL = port?) | what the ours are |
|---|---|---|---|---|
| PCR-RACK-56-9MM.mcam | 602 | 704 | VOLUME 604207.625 both; 437 nails <= 3.4e-5 (3 ids), 3 CUT rc differ | T5 flat 6 with the 0.36 taper (644 moves), T1 drill (55 cycles + 5) |
| PCR-RACK-96-10MM-SOLID-ENGRAVED.mcam | 775 | 473 | VOLUME 384825.344 both; 348 nails <= 5e-5 (1 id), 1 CUT rc | T5 (415), T1 drill (56 cycles + 2) |

(Ours went up against 10.aq because T5 now takes the 3-axis path like Mastercam and that path bails on its taper.)

**Answered:** Q2 of mw-engine-24: an old tool's pending moves stay hidden on screen (they count in the volume) until it is decoded
when Mastercam draws them.

**Next, in order:** drill tools and canned cycles (type 3 @1808357b0 case 3; how mcverify sends a cycle; racks' T1, buckle op 7);
the shoulder taper (T5) with the inverted cones / necks; the thread mill (BRACKET4); the side-plane row residual (@18052a060);
short-arc / CUT rc differences; when Mastercam draws an old tool's pending moves; chamfer `short` / x_deep_c; bull; rapids +
collision; Compare; 10.ak's rest.

### 10.as Drill tools and canned cycles (mw-engine-26, 2026-12-20; from 3e773cb4, master merged at e0ec981c)

**The drill (Mastercam tool type 3).** machsim @1808357b0 case 3 makes a `cadcam::mwDrill` (vtable @180d22a60) with @18037a490(this,
&dia (+8), holder, &len (+0x2a0), &flute (+0x290), arbor, &tip angle (+0x20), units) -> mwTypedRevolvedTool @180436070; @18037a860 keeps
the angle at +0x88 and checks it: ValidateTipAngle @18037a970 (1e-12 < angle <= 180, else error 0x8b4), ValidateIntersection
@18037a8e0 ((dia / 2) / tan(angle / 2) <= flute + 1e-6, else 0x840). It has no shaft object. mwverifier's solid for it is
@180707bd0: the cone @180704ab0((double)1e-5f, dia / 2, h = (dia / 2) / tan(angle / 2), from 0, 1), then the cylinder @180704b80
(dia / 2, flute - h, from h) (@180706e70, the other user of the constant, adds a second diameter: which tool, not looked at). The 1e-5f is the
constant at 0x180aa2198, also used by @18078ffa0 as the floor of an offset cone radius. Factory log for TOOLDR 6 40 20 118: "Cone
TopDiameter :6 BottomDiameter1.9999999e-005 ConeHeight:1.8025819 DistToTip:0", "Cylinder diameter :6 ... Solid-part (6<=6)
skipped"; checked, "3x-Non CuttingEdge Cylinder diameter :5.9879999 DistToTip:8.0059996" (the part above the flute: the drill's
diameter, as an end mill's shaft). The bottom radius matters: with 0 instead of 1e-5 the nails differ.
- Oracle: `TOOLDR dia len flute angle [units] [id]` (tools/peloader/mwv_oracle.c make_tool_drill); port CLI: TOOLDR in
  tools/tests/mw_field_cli.c; test tools/tests/mw_drill_oracle.sh: 19 of 20 identical (plunge, shallow, peck, holes, side,
  ramp, the racks' T1 on its grid, odd grid with an arbor, a 90 degree point, an arbor in the stock); arbor_c not ported (the
  checked shaft's shrink by 1.001 x the chord tolerance, as chamfer x_deep_c).
- App: verify.c vf_tool type 3 -> VF_MW_DRILL (mw_ch = h, mw_cang = angle; -1 = ours when a check above fails, what Mastercam
  does then is not decoded); mw_la = shoulder_len as it is and mw_sd = dia (the shaft element); trace line `TOOLDR`.

**How Mastercam's Verify sends a canned cycle** (mcverify.dll; the move loop FUN_18001b6f0 is not decompilable by Ghidra, read
with objdump). Mode 7 (OutputMoriDrillCycles, +0x18 of FUN_180038760's object) writes the APT text "CYCLE / DRILL"
(FUN_1800098e0); every other mode expands the cycle into lines:
- NCI 81 (gcode 0x51, @180021749): +0x5d0 = rec+0x68 - rec+0x70 (initial - R); pecks +0x5d8 / +0x5e0 / +0x5e8 = |+0x48| / |+0x50| /
  |+0x60| (@18002128f). For a 3-axis drill op (type 2), @180021a22: +0x5c0 = the initial point z (+0x98), +0x5c8 the R plane. (The
  multiaxis types 0xb..0xd / 0x15..0x17 take another path; GetProdEnableBits & 0x120 with other op types keeps them relative.)
  NCI 100 (@1800212e8): +0x5d0 = (+0x38) + offz - (+0x40); +0x5c0 stays the 81's.
- Op type 0x1c -> FUN_18000e030; 4 / 0x6c / 0x9a (FUN_180019d50) -> FUN_18000efc0, one move; else FUN_18000e1b0(this, the last
  point +0x6e8, the hole, the axis +0x128): (no move sent yet: a rapid to (x, y, +0x5c0)); a rapid from the last point to (x, y,
  +0x5c0); a rapid to R = that point + unit(hole - it) x +0x5d0 (FUN_18000ec70); the feed FUN_18000d780; back to (x, y, +0x5c0), a
  feed for cycles 3, 4, 7 (FUN_18000f230), else a rapid (8 too; ops 0x37 / 0x1c rapid).
- FUN_18000d780 (the cycle op +0x11c0): cycles 0, 3..7 zero +0x5d8 / +0x5e0; cycle 1 sets +0x5e0 = +0x5d8, and (with 0, 3..7)
  +0x5e8 = 0; others (2) keep them. A zero first or further peck: one feed to the hole. Else from P = R, D = |hole - R|, peck i
  (+0x5d8, then +0x5e0): for cycle 1 (and for 2 from the second peck, by +0x5e8) a rapid back - cycle 1 to R, of no length the
  first time - then the feed from R to R + unit(hole - R) x (|R - P| + peck), or to the hole when peck > D; P = there, D =
  |hole - P|, below nc_tol (config 1008) the end.
- App: verify.c mw_drill_cycle (vf_cut wraps the old vf_cut1 and keeps the last point, VF.mw_last, cleared with the field).
  NCM_DRILL (100 records, made-here holes) for cycles 0, 1, 3..7; cycle 1 needs VF.nc_tol (cui_verify.c sets it from
  mc_systol_units(IsMetric())->nc_tol; cam_cli / tests leave 0: the pecks stay ours); cycle 2 (chip break: +0x60 is not in
  NcMotion) stays ours. NcMotion.init (nc_post.h / .c, one field, one line: the initial height EV_DRILL already had) - the posting
  agent's files. A stored op's 81 is still Backplot's four moves (nc_post.c E_nci_mill_81) without pecks: a peck 81 of a stored
  op differs from Mastercam's moves (not seen in the test parts; to do).
- The racks' T1 ops are made here (.mcamui: Peck Drill G83, peck 3, R 2, depth -17.5, clearance 2): 56 / 55 holes now all port.

**Residual found:** one nail of the 96 rack (64, 119) at the circle's edge of a plunge (hole 35.642 80.483 on the full stock
grid dx 0.763359): the DLL's row 119 is (56, 64], the port's (56, 63] (gdb @1804f9490 vs MWCONE_TRACE "C" lines); the arc is the
same (@1805c54c0: r 3, e 3); the nail is 5.4e-5 outside r = 3, and the DLL writes it with the cone's formula (normal
(-2.963, 0.470, 4.99)). So @1805c54c0's crossing (or its column rounding) is wider than arc_apply + colh by >= 4e-5 there: not
decoded (8.8 mm3 of 353175). Reproduce: header of rp96d (CUBE -10.25 -10.75 -38.0999985 89.75 124.25 0, PRECISION 0.759375036,
TOOLDR 6 57 48 118), CUT 35.6419983 80.4830017 2 35.6419983 80.4830017 -17.5.

**Per-part table** (app 13:32 build; replay = the trace through mwverifier.dll and the port):

| part | port moves | ours | replay (DLL = port?) | what the ours are |
|---|---|---|---|---|
| buckle-v12.mcx-9 | 17143 | 2 | VOLUME 5201.23438 both; 1 ARC rc, 1 nail 5e-6 | 2 chamfer rapids np 1 (op 7's drill cycle now port) |
| BRACKET4.mcx-9 | 22960 | 121 | VOLUME 10563.1387 both, nails identical | T8 type 24 thread mill, 3 chamfer rapids np 1 |
| tramming-rod.mcx-9 | 7818 | 3 | VOLUME 41300.1211 both, nails identical | 3 rapids np 1 |
| NAKTO-BRAKE-BRACKET.mcx-9 | 15463 | 0 | VOLUME 26998.0996 both, nails identical | - |
| PCR-RACK-56-9MM.mcam | 1090 | 644 | VOLUME 572515.375 / port .438; 1908 nails <= 3.4e-5 (3 ids), 4 CUT rc | T5 flat 6 with the 0.36 taper (644) |
| PCR-RACK-96-10MM-SOLID-ENGRAVED.mcam | 1784 | 415 | VOLUME 353175.312 / port 353184.156: the edge nail above; 2347 nails <= 5e-5, 2 CUT rc | T5 (415) |

(The racks' volumes changed against 10.ar because the drill cycles are now Mastercam's moves: pecks, rapids from hole to hole.)

**Next, in order:** the edge-nail residual above (@1805c54c0); the shoulder taper (T5) with inverted cones / necks; the thread
mill (BRACKET4); the side-plane row residual (@18052a060); short-arc / CUT rc differences; when Mastercam draws an old tool's
pending moves; chamfer `short` / x_deep_c / drill arbor_c (the checked shaft's shrink); chip break pecks (+0x60 into NcMotion);
a stored op's peck 81; bull; rapids + collision; Compare; 10.ak's rest.

### 10.at The border grid's epsilon; the lanes' spacing; tapers on a straight shank; what rapids and the thread mill need (mw-engine-27, 2026-12-20; from 63fefc70, master merged: nothing new)

**The border grid's epsilon is the stock's, not 1e-5** (the 96 rack's edge nail of 10.as). The faces' column / row bounds
(@1805523d0 / @180552450: floor(((x +/- eps) - x0) / dx)) read eps from the grid record each intersector builds (@18048b050, called by
the intersectors' ctors @1804bbcc0 / @1803706bc / @1804bd615): +0x10 / +0x3c = @18048b910 = (float)pow(10, floorf(log10f(|1e-6f x m|)))
with m the largest of |x0|, |x0 + lx|, |y0'|, |y0' + ly'| (abs in double, then float); y0' / ly' are the grid's slice (@18048b9b0 with
the pair (n, i): rows = ny / n (+1 for i < ny % n), y0' = i dy + y0, ly' = rows n dy). gdb (rack 96 replay): n 1, i 0, so y0' = y0,
ly' = ny dy; eps 1e-4 there (124.25), 1e-5 on the smaller stocks (60 x 50: 6e-5 -> 1e-5). With 1e-4 the hole's edge row 119 is
(56, 64] as the DLL's. Port: MwField.geps (mw_field.c mw_field_geps), mw_cone.c EPS. **Not decoded:** where n comes from in
Mastercam (the oracle runs one OpenMP thread; mwverifier reads Software\ModuleWorks\5axcore\OpenmpParams ThreadCount): with n > 1
the slices' y ranges differ by a few dy, which changes eps only across a power of ten, and the rows' (row - i) / n indexing
(@1805523d0's flag path) is not ported either.
**The lanes' spacing** (the racks' 1908 / 2347 nails <= 5e-5 of 10.as, and the "side-plane row residual @18052a060" of 10.aq: the
same thing). The face rasterizers (cone @1804fde70 -> @1804f9490, inclined plane @1804fe680 -> @1804f9820, horizontal @1804fe3d0 ->
@1804f96f0) pass the 4-wide writers x0' = dx * 0 + x0 and dx' = (x0 + dx) - x0' (the face's grid +0x14 dx, +0x1c x0): on the racks
0.76335907 for the grid's 0.763358772. Lanes {0, dx', dx' 2, dx' 3} (0x1809f1660 / 0x1809f1690), step dx' 4 (0x1809f16a0), start
(lo + 1) dx' + x0; the scalar tail keeps col dx + x0 (gdb at 0x1804f956f: xs, +0x48 dx', +0x50 4 dx', [+0x58] the offsets; the tail
nails equal the port's). Port: mw_cone.c lane_dx in cone_row and plane_row. (swc_diag_row's lanes, @1804fd750 / @180500a20's
caller, use another set-up; not changed, no oracle case differs.) Oracle: mw_drill_oracle rack96 / rack96_c (the 96 rack's hole
on its stock: plunge + retract); all MW oracles as before.
**Tapers on a straight shank.** machsim @1808357b0 case 10 (ms_toolconv7.c l.438-470) builds mwEndMill @18040ed20 from the diameter,
the shaft @180435e40(ShoulderDiameter, length), the arbor, the holder and the flute: no TaperLength; TaperLength / NeckDiameter only
shape the arbor contour of shank types 1 / 2 (@18084a820, 10.ah). So the racks' T5 (shank 0, taper 0.362) is VfTool.mw_narrow's
case (verify.c vf_tool: mw_narrow no longer needs taper / neck 0 when the shank is straight). Both racks' T5 now go through the port;
the 18 / 16 moves left are rapids (below).
**Rapids (item 9, observed, not ported).** Oracle (CUBE 0 0 -20 60 50 0, TOOLS END 10 50 10 8, Mastercam's BEHAV, VRES): a rapid
whose flute is in material: "CUT rc 1 result 1", nails = the same move as a feed; a rapid whose flute is below the stock and whose
shaft cuts: "CUT rc 1 result 0" (the shaft's rapid report suppressed), but VOLUME 47569.28 against 46529.75 as a feed (1783 nails
differ): in rapid mode the factory makes the shaft three intersectors ("Cylinder diameter :10 DistToTip:10 Height:40", then a checked
"diameter :9.9998798 DistToTip:10.00006 Height:39.999882", then the first again), the checked shaft's shrink being item 7's
(x_deep_c / arbor_c). The racks' retracts inside their holes give the same nails and rc both ways (rack 96 T5 hole 1, RAPID 1 vs
none: identical), but that is not a port: the app keeps a rapid whose shaft / arbor / holder box reaches the stock in our engine.
Next for rapids: the rapid mode's element set-up (10.aj: every element a collision record at tolerance -1e-4, flushed after each move,
the first rapid's extra cut record, @18007fed0) and the checked shaft's solid (the 6e-5 shrink).
**The thread mill (type 24, BRACKET4 T8; item 3): what it needs.** machsim @1808357b0 case 0x17 / 0x18 -> @18083d4d0 (holder from
@1803fa880) -> @18083d350: the tool's TlAssemblyItem::GetProfile (Mastercam's tool profile; tlcore TlProfileBuilderParametric, ported as
viewer/toolprofile.c tp_build incl. makeThreadMill 0x18014a220) -> @18083e930 -> @18083ef80 (the profile's entities into a contour,
not decoded) -> @18083daa0(flute +0x290, len +0x2a0, TruePhysicalLength, holder, contour; when 0 < param_9 and len - flute <=
2 param_9 the cutting length is len) -> @18083dc20 (the revolved tool from the contour, not decoded) -> @18083cb20. A thread form is
lines (UN / ISO: a V), so the engine's parts are cones, both upright and inverted (the tooth's upper flank narrows upwards).
**Inverted cones (item 2's rest): what the DLL draws.** arbor taper_down (PTS 9 0 8 10 8 30): factory "Cone TopDiameter :16
BottomDiameter18 ConeHeight:10 DistToTip:50", "Sweeper: cone (botR=9, topR=8 ...)", the cylinder 16 above skipped (16 <= 18). Its
nails are NOT the large disk's alone: against ARBOR CYL 18 the same moves (a line, then a ramp down) differ in 187 nails, which carry
cone normals (e.g. (2.5, 8.65, 17.29)): on a move going down the side (facing down-outwards) leads. So the cone sweeper's faces with
the axis reversed (@18053d8a0 / @18054a250 place it, mw_cone.c c->inv) have to be decoded as 10.al-10.an did for the upright one.
**Not done this session:** short-arc rc (buckle move 12, a -4.3 deg arc: one chord per element, the flute's chord writes 6 nails
(6 -> 3, the arc's own ids) in both, yet the DLL returns rc 0: its "Intersected" for that chord is not the port's "a nail changed";
not decoded; the nails are identical); chip-break pecks (NcMotion needs NCI 81 +0x60 and +0x50 (the subsequent peck, +0x5e0 of
cycle 2), and the Ev list carries neither: more than the one approved line in nc_post.c; no test part uses cycle 2).

**Per-part table** (app 14:31 build, 389eb51d; replay = the trace through mwverifier.dll and the port, VOLUME then NAILS):

| part | port moves | ours | replay (DLL = port?) | what the ours are |
|---|---|---|---|---|
| buckle-v12.mcx-9 | 17143 | 2 | VOLUME 5201.23438 both, nails identical; 1 ARC rc (move 12) | 2 chamfer rapids np 1 |
| BRACKET4.mcx-9 | 22960 | 121 | VOLUME 10563.1387 both, nails identical | T8 type 24 thread mill, 3 chamfer rapids np 1 |
| tramming-rod.mcx-9 | 7818 | 3 | VOLUME 41300.1211 both, nails identical | 3 rapids np 1 |
| NAKTO-BRAKE-BRACKET.mcx-9 | 15463 | 0 | VOLUME 26998.0996 both, nails identical | - |
| PCR-RACK-56-9MM.mcam | 1716 | 18 | VOLUME 446271.344 both, nails identical, rc identical | 18 T5 rapids (retracts from -32 through the holes; the shaft's box reaches the stock) |
| PCR-RACK-96-10MM-SOLID-ENGRAVED.mcam | 2183 | 16 | VOLUME 324959.469 both, nails identical, rc identical | 16 T5 rapids (as above) |

(The racks' volumes are lower than 10.as's because T5's cuts now count; their nails were already DLL = port for T1.)

**Next, in order:** rapids through the port (rapid mode's element set-up and the checked shaft's shrink: clears the racks, tramming-rod,
buckle and BRACKET4's chamfer rapids); inverted cones (the reversed-axis cone faces); the thread mill's profile -> contour -> tool
(@18083ef80 / @18083dc20) and its arcs (BRACKET4); short-arc rc; when Mastercam draws an old tool's pending moves; chamfer `short` /
x_deep_c / drill arbor_c; chip-break pecks (needs the user: below); a stored op's peck 81; bull; Compare; 10.ak's rest.

### 10.au Rapids through the port; the engine's default tolerances; the chamfer's short flute (mw-engine-28, 2026-12-20; from 46d0c213, master merged at cbc66374)

**The engine's default collision tolerances are 0.006, not 1e-4** (GETF 100 / 102 / 104 / 106 / 108 = 0.00600000005, GETF 110 =
5.99999985e-05; gdb of @1802b6ba0's block param_5: +0 .. +0xc 0.006 (flute, shaft, arbor, holder), +0x10 6e-5, +0x14 0.006, +0x18
0.00059999997; the same at PRECISION 0.2 / 0.5 / 1.3 and in inch). So 10.ap's x_deep_c and 10.as's arbor_c ("Cylinder diameter :9.988
DistToTip:10.006", "5.9879999 / 8.0059996") are the checked shaft's own tolerance (the oracle cases do not SETF 103), not a chord
tolerance: mw_field_cli's default is now 0.006 and both cases pass; the app's "chamfer / drill with a checked holder reaching the stock
-> ours" is gone (its holder has Mastercam's HolderCollisionTolerance 0).

**Rapids** (Mastercam: SetRapidMode slot 150 per move from IsRapidMove, 10.aj). Per element @1800809d0 with the move's +0x54:
- @1802b1d30(map +0x30 keyed by the element's uniqueId, removes, L = context +0x20, eps = context +0x2c, move): the element keeps the
  length of the rapids so far and the last end; reset to 0 when the move starts more than eps from that end (|d|^2 > eps^2; a new entry
  starts at the move's start). acc < L: the whole move is the cut part when acc + len <= L or |len| <= eps, else it splits at f = (L -
  acc) / len (mwvToolTraceShrinking::Shrink @180481080: [0, f] the cut part, [f, 1] the collision part); acc >= L: all collision. Then
  acc += len (ComputeTipTranslationLength @18024fb50), end = the move's end. gdb: L = 0.006 by default and = SetCollisionTolerance's
  value after SETF 99 (0.1524); eps 5.99999985e-05.
- The cut part: @18007fed0 with param_8 0 -> record +0x93 = 1: its own intersector (factory log: a second "Cylinder diameter :10" for
  the key), stamped after every move (@1805bf440's +0x1c). The collision part: @18007f480 -> its own intersector of the solid shrunk by
  @1802b6ba0's rapid tolerance: the block's +0x10 (6e-5: "Cylinder diameter :9.9998798 DistToTip:10.00006"), or, when the part goes up
  along the axis (@1802b6f00: d / |d| . axis > 0.9998, or no translation; @180263de0 of the tool taken as true) the larger of it and the
  element's tolerance, at least +0x18 for the flute / shaft ("9.6952 DistToTip:10.1524" after SETF 99 0.1524); its record removes
  material (+0x90) and has +0xa0 (rapid) set, so it is stamped after every move; its "Intersected" is the element's collision.
- "done" (@18007f480 param_9; settings +0x368 is 1): set when the record's +0x94 is 0 or the result has bit 2, and on the nail field
  (workpiece slot +0x18 0) when the move is not a rapid or the element is not the flute. So only the flute is then cut again as a feed
  through its ordinary intersector (the third "Cylinder diameter :10 DistToTip:0" of the log). Bit 2 is not decoded (never seen).
- The result: Cut's materialRemoved = the cut parts and the flute's feed cut; GetVerificationResult = 1 << (type - 1) of the elements
  whose collision part intersected, unless mwvToolBehavior +2 (rapidCollisionReportSuppressed = !CollCheck) is set: Mastercam's
  shaft / arbor ("CUT rc 1 result 0" for the shaft below the stock).
- Port: mw_cut.c rapid_split / rapid_tol / rapid_el / sib_make (MwCyl ra, rb[], f93, rrec, dropped; MwTool rapid, etol, rtol, rmin,
  rlen, reps, rsup, racc / rend), mw_tool_rapid, mw_tool_set_tol. The ball's shrunk solid ("Sphere diameter :9.9998798 DistToTip:
  5.9999998e-005": offset max(-0.99 r, ntol), diameter 2 off + 2 r in floats) is ported (coll_shrink) for the rapids' collision part
  (a checked ball's feed still -1). A shrunk solid the factory drops (a shaft of length 0) makes no intersector. Not ported: an arc's
  rapid; the general intersectors' shrink (log "Created one-sided intersectors ... offset -5.9999998e-005", "Sweeper: cylinder
  (r=3.9999399, distToTip=5.9999998e-005, height=44.999878)": the profile offset, not decoded; the 96 rack's 2 rapids of T6).
- App: verify.c mw_try sets the mode per move, the tolerances from VF.mw_ctol (cui_verify.c: vf_set.coll_tol in the job's units; 0
  = the engine's 0.006), rsup from v->check, v->hit |= MwTool.coll; the trace writes SETF 99, RAPID 1 / 0 and BEHAV from v->check, so
  the replay through the DLL is in rapid mode as Mastercam's is. Oracle: tools/tests/mw_rapid_oracle.sh (24 of 24: the shaft below the
  stock, the flute in material, a vertical retract, short rapids at the split, a chain broken by a feed, diagonals, a holder, an arbor
  of cones, a chamfer, a drill, two ball cases; each with Mastercam's SETF 99 0.1524 / 107 0 and with the engine's defaults).
- Also found: a cone flute's element box is its profile data (the whole flute), not the cone's height (a chamfer mill below the
  stock's bottom: the cone writes the nails its shaft lowered; mw_cut.c / verify.c mw_tool_elbox for VF_MW_CHAMF / VF_MW_DRILL).

**The chamfer mill's short flute** (flute < h; mw_chamfer_oracle short / short_c, now 28 of 28): factory log "3x-CuttingEdge Cone
TopDiameter :9 BottomDiameter3 ConeHeight:3", then "3x-Non CuttingEdge Cone TopDiameter :12 BottomDiameter9 ConeHeight:1.5 DistToTip:3",
"Cylinder diameter :12 DistToTip:4.5 Height:45.5" skipped (no wider). Port: the flute's cone tip / 2 -> rf at the flute's top, the shaft's
cone rf -> dia / 2 up to h, the shaft's box its profile data. rf = tip / 2 + (dia / 2 - tip / 2) x flute / h (the profile's line at the
flute; the one case is exact, the rounding of other values not compared).

**Render draws what every intersector has pending** (item 5, when Mastercam shows an old tool's moves). Oracle (tools/peloader --mwv,
NAILS before and after a RENDER, slot 211): the Render stamps the pending intersectors of the whole map, the old tools' included (a
plunge of T1, a tool change, moves of T2, RENDER: 317 nails change, the old plunge's among them); a VOLUME after it changes nothing
(the volume already counts pending cuts); a RENDER between two moves changes only nail ids (7 nails, one id 8 -> 4), not heights.
mw_mesh_oracle: the mesh a RENDER returns is the field before that stamping (stamping first makes 13 of 42 renders differ; stamping
after the mesh: 41 of 42, one normal of quality render 4), so the stamping changes only the following moves' ids. Not taken into the
app or the CLI (both reverted): the app's mesh reads the nails and the per-move peek already lowers the columns, so the picture is the
same; stamping at each display would make nail ids depend on when the screen is drawn (a question for the user, the report).

**Chip-break pecks** (cycle 2; item 6, from bee42612: NcMotion.peck2 = NCI 81 +0x50, cb_retract = +0x60; CamParams.drill_peck2 /
drill_cb_retract for ops made here). mcverify FUN_18000d780 (the cycle's +0x11c0 switch: cycle 2 is the default case, so it keeps
+0x5d8 / +0x5e0 / +0x5e8 = |first peck| / |further peck| / |chip-break retract| and sets the flag that from the second peck on retracts
when the retract (c) > 0): a rapid back to P - c x unit(hole - P), then the feed by c + peck along unit(hole - P) (to the hole when the
peck > the distance left), c = +0x5e8 after it; a zero first or further peck: one feed. verify.c mw_drill_cycle (cycle 1 unchanged).
mw_drill_oracle chipbreak / chipbreak_c (the expansion of peck 5 / 3 / retract 1 at 30,25 to -15): KNOWN, the volume and every height
equal to the DLL, the last move's rc (up from the hole's bottom) 1 in the port and 0 in the DLL, and one nail of the hole's wall takes
its id; the same with feeds only (not the rapid), not with fewer pecks before it (the cone intersector; not decoded). The .mcamui op
file keeps no drill_peck2 / drill_cb_retract (cam2d.c PKEYS, the posting agent's file): an op loaded from it has 0, one feed.

**misc verify_holder_miss** (BRACKET4, a chamfer mill's contour to -30 under the holder): "removed 251.16 mm3, 1 rapid-collision
warning(s), 1 collision(s)" -> "removed 534.52 mm3, 0 rapid-collision warning(s), 1 collision(s)". Its MCAM_MW_TRACE through the DLL:
VOLUME initial 19306.2422 current 18771.7246 (534.52 removed), the port the same, rc and nails the same; the one collision is the last
rapid (up from -30, "CUT rc 1 result 1": the flute). The old 251.16 was the columns' path (a rapid with the checked holder was ours);
the rapid-collision warning is ours (the columns lowered by a rapid), and this rapid lowers none.
Blessed (the only misc change). verify_stop_collision (final -60) is unchanged: its trace's 29 port moves = the DLL (18804.7812), and
2 moves are ours (npl 1: T10 has no holder record, mw_hold -1, so the holder part that meets the stock at -32 is the columns'; the
Collision Report's "Holder" comes from there).

**Per-part table** (app d890eb70 + master 17dd0b3f, 16:12 build; all ops verified offscreen with MCAM_MW_TRACE, the trace through the
DLL and mw_field_cli; scratch table.sh tab3):

| part | port moves | "# ours" | DLL = port volume | rc diffs | nails differ | notes |
|---|---|---|---|---|---|---|
| BRACKET4 | 22963 | 118 | 10563.1387 | 0 | 0 | the 118: all T8's thread mill (kind -1, item 3) |
| buckle-v12 | 17145 | 0 | 5201.23438 | 1 | 0 | move 12's short-arc rc (item 4) |
| NAKTO-BRAKE-BRACKET | 15463 | 0 | 26998.0996 | 0 | 0 | |
| PCR-RACK-56-9MM | 1734 | 0 | 446271.344 | 0 | 0 | |
| PCR-RACK-96 | 2199 | 2 | 324959.469 | 0 | 0 | T6's 2 rapids: the general intersector's shrink |
| tramming-rod | 7821 | 0 | 41300.1211 | 0 | 0 | |

**Not done:** inverted cones (item 2), the thread mill (3), short-arc rc (4: buckle's move 12, 10.at; the DLL's "Intersected" not
decoded; the chip-break case's last rc above may be the same thing), a stored op's peck 81 (6: Backplot's four moves, nc_post.c), bull, Compare, stock from solid / STL, 10.ak's rest; the general intersectors' shrink (above).

### 10.av Inverted cones; the thread mill; the volume calculator's block cache (mw-engine-29, 2026-12-20; from e9a824e0, master merged at 7d23419a)

**Inverted cones** (6c87ddb6; item 1). The mwvCone with its axis reversed (+0 inverted): @18053d8a0 / @18054a250 place it with the
bottom point at the solid's top (P - (-h)) and the top point at P (the tip + zb); the frame @1805c6100 (0, 1, 0, -1); the cone surface
@1805c6a20 with d = (0, -0, -1), +0x9d plus = (A < 0) == (A < 0 && c2 > 0), +0xa0 sg = -1 when A < 0 && c2 < 0; @1805c9000 swaps the
arc's ends when the axis points down (flags in = zpos, out = !zpos); @1805c9510 -> @1805c8f70 empty for an axis down; @1805c6330 of
the -Z projection empty for an inverted cone; slot 3 @1805c7d40 passes the move with its axis reversed (@18054db70) to the cone's parts;
@18053eda0 picks @1805c7c60 (+2000 when inverted, else +0x248) at the lower point (+0xa38, +0x1d78) and @1805c7d00 the other at the
upper point with the move flipped (+0x1d7c); @18053e8c0's caps +0x420 / +0x5f8 at the cone's top (+0xa2c, +0x1d80). gdb (arbor
taper_down ramp): +0x78 9, +0x7c 8, +0x80 9 (= +0x4c), B z 22, T 12, axis (-0, -0, -1), frame (0, 1, 0, -1), apex z 102. The
sweeper's disks (+0x1548 / +0x1960) are the same either way. Port: mw_cone.c (MwCone cz, sr, lr; cone_face zref, cone_pts,
proj_ivl, ramp_sweep), the arbor / holder guards in verify.c dropped. mw_arbor_oracle inv_* (14 cases) and mw_holder_oracle inv_*
(6) identical on the first run; verify_test's "holder with an inverted cone" now expects the cone through the port.

**The thread mill** (item 2; Mastercam types 23 / 24 -> cadcam::mwGenericRevolvedTool). machsim @1808357b0 case 0x17 / 0x18 ->
@18083d4d0(out, op tool, holder, x) (the holder copied, @1803fa880) -> @18083d350: TlAssemblyItem::GetProfile = toolprofile.c tp_build
-> @18083e930 (the entities, 0x30 bytes: +0 type 2 line / 4 arc, +8 x0 y0 x1 y1) -> @18083ef80(contour, &entities) (the contour
@1800bb220, vtable 0x180cc2550; lines @180847210 kept when longer than 0, arcs @180846d30) -> @18083daa0(out, flute +0x290, len +0x2a0,
TruePhysicalLength, &contour, &holder, 0, &flag, x) -> @18083dc20: @18083ed70 (nothing with the byte 0), @18083d150 (@18083fc40,
@18083ecb0 the x shift), @1805c4730 splits the contour at the flute, len and TPL (a splitting line from x0 to 2 x the contour's width,
the visitor 0x180d2a478), @18083d220 moves each part to its own base, @1803c3e90 makes each a profile (IsMetric), @180372a00 the part
above TPL into the holder's definition (then the real holder appended, @1803fabb0 / @18083cca0), @180481c70 the tool (cutting edge
@1803fb060, shaft @18053dcd0, arbor @18047d4d0). The 3-axis factory makes each part's solids as for an arbor's contour
(mw_profile_solids). BRACKET4's T8 (4.8, flute 1, len 15, TPL 50; tp_build 8 lines): factory log "3x-CuttingEdge Cone TopDiameter :4.8
BottomDiameter2.202 ConeHeight:0.75 DistToTip:0", "Cone TopDiameter :3.934 BottomDiameter4.8 ConeHeight:0.25 DistToTip:0.75" (an
inverted cone), "Solid-part (diameter 4.8 <= 4.8) ... skipped", "3x-Non CuttingEdge Cylinder diameter :2.9 DistToTip:1 Height:14",
"3x-Arbor Cone TopDiameter :6 BottomDiameter2.9 ConeHeight:3.5 DistToTip:15", "Cylinder diameter :6 DistToTip:18.5 ... skipped";
the elements' profile data (gdb at 0x1800ff8b0) 4.8 1 0 / 2.9 14 1 / 6 15 15: the step at the flute's height (1.967 -> 1.45) belongs
to the cutting edge (else the shaft's box would be 3.93 wide). Port: mw_cut.c mw_tool_add_profile (prof_part: the part between two
heights; a horizontal line on the lower height belongs below; the tip's line to the first part), verify.c VF_MW_PROF (mw_pseg from
tp_build, lines only; the holder on such a tool, a profile above TPL, arcs: our engine). Oracle: TOOLPROF flute len tpl x n x0 y0 x1 y1
... (mwv_oracle.c make_tool_profile: the entities, @18083ef80, the holder's autoptr copy, @18083daa0). mw_thread_oracle.sh 15 of 16
(KNOWN helix_c below).
**Not decoded:** @18083daa0's x (a settings value: virtual slot 0x150 of FUN_1801888e0(FUN_180188890()) in @1801a3e40): when 0 < x
and len - flute <= 2 x, the cutting length is len. The port (and the oracle, x = 0) cut at the flute. Which value Mastercam's settings
give is open (T8: len - flute = 14).

**The volume calculator** (the workpiece's +0x120, @18025e040): the blocks' sums (10 x 10 nails) are kept; @18025d500 sums again
only the blocks the box of the moves since the last call reaches (@1800bc070 per axis: floor((v - origin) / spacing) / 10, the end
+ 1, clamped), then empties the box and adds up all the blocks. The box: NonParallelPostProcessing @18007eca0 -> @1802b67b0 ->
@1803eb580 (the sub-volumes) and @18025e3b0 (a visitor, slot 2 -> the union @18003c470) with the move's mwvToolMoveSimulationResults,
merged per intersector (@1800fb680 -> @1800fb5b0 IntersectLinearMove_DispatchSolid -> @1802b70c0). The result box (gdb at 0x1800fb7bf)
is the move box with the wider of the element's profile radius and its solid's (an end mill's shaft, shoulder 8 under a 10 flute: the
cylinder's 5; shoulder 14: the profile's 7; T8's arbor: 3, z from its profile 15 .. 30). A nail cut outside the box keeps its block's
old sum: T8's arbor cone writes the nails on its box's top edge (y = 18 exactly, a block boundary), which the DLL's VOLUME does not
count (t_deep 19727.58 against the nails' 19657.65). This was also mw_holder_oracle's KNOWN inch / inch_c (VOLUME 8.674 / 8.636 with
equal nails): now identical. Port: mw_field.c mw_field_volume (vblk, vbox, vall) and mw_field_mark; mw_cut.c mark_box (the sub-volume
marks use it too).
Open: in rapid mode the DLL's box ends at 59.999939 (55 + the collision part's 4.99994), the port's at 59.9998779 (the cut part's end
m + 5): the collision part's result box is not the port's (volume and nails equal in the cases).

**The engine's default collision tolerance is 1e-4 x the stock's largest length** (GETF 104: 0.004 for a 40 x 30 x 20 cube, 0.006 for
60 x 50 x 30, 0.01 for 100, 0.0077 for 10 x 10 x 77, 1e-4 for a 1 mm cube; PRECISION does not change it), not a constant 0.006 (10.au
saw 0.006 because its cubes were 60 long). Mastercam always sets slot 99 (CollisionTolerance) and 107, so the app is not affected;
mw_field_cli's default 0.006 is only right for 60-long cubes (the thread oracle sets SETF 99 0.006 as Mastercam's trace does). Where the
DLL computes it is not decoded.

**KNOWN mw_thread_oracle helix_c** (also with an end mill, TOOLS END 4.8): a full-turn helix (360 deg, dh -1) with the shaft checked:
nails and volume equal, the DLL's result 2 (the shaft collides), the port's 0. The port takes the helix as drilling along the axis
(@1802520e0 -> @18024fbf0: the trace's slot 1 / slot 2 ends -> @1802504d0) and runs the flute first; a 180 deg helix agrees. What the
DLL's helix trace gives as its end for a full turn is not decoded.

**The trace** now writes HOLDER NONE for a tool without the port's holder (the replay used the last tool's holder before).

**Oracles** (after 4f6d790e): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98 (inch / inch_c fixed), general 49/49,
chamfer 28/28, drill 22/24 (chipbreak / chipbreak_c known, 10.au), rapid 24/24, mesh 42/42, thread 15/16 (helix_c known).

**Per-part table** (app 4f6d790e, 20:53 build; all ops verified offscreen with MCAM_MW_TRACE, the trace through the DLL and
mw_field_cli; scratch table.sh tab3):

| part | port moves | "# ours" | DLL = port volume | rc diffs | nails differ | notes |
|---|---|---|---|---|---|---|
| BRACKET4 | 23081 | 0 | 10123.1074 | 0 | 0 | T8's thread mill through the port (was 118 ours) |
| buckle-v12 | 17145 | 0 | 5201.23438 | 1 | 0 | move 12's short-arc rc (item 5) |
| NAKTO-BRAKE-BRACKET | 15463 | 0 | 26998.0996 | 0 | 0 | |
| PCR-RACK-56-9MM | 1734 | 0 | 446271.344 | 0 | 0 | |
| PCR-RACK-96 | 2199 | 2 | 324959.469 | 0 | 0 | T6's 2 rapids: the general intersectors' shrink (item 3) |
| tramming-rod | 7821 | 0 | 41300.1211 | 0 | 0 | |

**Next (item 3, the general intersectors' shrink):** the general factory @18033be90 is not in the decompile store
(~/mastercam-re/work/mw has no v_*.c with it): decompile it and the profile offset it applies to a collision part ("Created one-sided
intersectors ... offset -5.9999998e-005", "Sweeper: cylinder (r=3.9999399, distToTip=5.9999998e-005, height=44.999878)": numerically
the 3-axis cylinder's shrink for that case, but the offset is the profile's, so a cone / step can differ), then sib_make's
"the general factory's shrink: not ported" (mw_cut.c). Then items 4-7 as listed in the task (Render stamping, short-arc rc, peck 81,
bull / Compare / stock from solid).

### 10.aw Slot 0x150; the general factory's shrink; Render's stamping; SmoothAnimation (mw-engine-30, 2026-12-20; from mw-engine-29 2abee5f7, master merged at bda1c93a)

**Settings slot 0x150 (7c3d080f).** Read in @1801a3e40 and passed to @18083daa0 as x: mwMachsimObjectBVNet slot 42 @1801f06a0 ->
the singleton @18132ec50 (mwMachSimThreadManager, ctor @180064ed0) +8 = mwMcamUbvsEventListenerImpl (vtable 0x180cb4e48) slot 16
@18006b8b0 = its float +0xd0, set by slot 14 @18006c2a0 = SetUBVSStoredData(sampleFileNamePath, collisionTol), which UBVSLauncher.cs
l.167 calls with instance.Tolerances.CollisionTolerance (job units). mwMachsimObjectStream's slot 42 returns 0. @18083daa0: when
0 < x and length - flute <= 2 x, the cutting length is the whole length (mw_tool_add_profile's x; verify.c mw_prof_x = the
collision tolerance). mw_thread_oracle: new cases xlen / xno / xedge / xeq. Decompiles: ~/mastercam-re/work/mw/ms_slot150.c.

**The general factory's shrink (3da725e0).** @18033be90 (~/mastercam-re/work/mw/v_genfact.c): for a OneSide element the profile is
offset by @1804c3e90 (mw2dPolygonOffseter @1807a19a0; @1804c3620 = OffsetProfileAlongX) with the tolerance clamp; for exactly one
cylinder sweeper that is gen_cyl_shrink (min(0.99 h/2, 0.99 r) when offset < 0; r + off, bottom zb - off, height in doubles, floats)
- the DLL's CUTSIMLOG "Sweeper: cylinder (r=3.8476, distToTip=0.1524, height=44.695198)". Cones / steps: still NULL (not ported).
@18011ae80 (1e-8 x tool size) not ported. mw_rapid_oracle: new gen / gensm cases (28/28).

**Render's stamping (da494621).** mwvEngine_Render @180056c60 (~/mastercam-re/work/mw/v_render211.c): the first Render requests a
full redraw (@1800f6550(workpiece, 2) -> the state +0x194 @1800ef120); WorkpieceRenderVisitor @18006e2f0 on state 3 calls slot 6
@1803ea2e0 -> slot 0x130 (@180269230 -> @18032ddd0: every intersector's slot 2, the old tools' too) and sends every sub-volume;
Render ends with @1800f6550(workpiece, 0). SetMeshQuality (a change), SetRenderOptions (ShowEdges differs, @180062310) and
SetMeshColor (new bytes, @180060c90) request it; incremental Renders do not stamp (gdb: @1805beda0 only at full renders).
mw_field_redraw / mw_field_render_begin / _end; the app at each display (verify.c mw_mesh_out) with RENDER / RENDEROPT / MESHQ /
MESHCOLOR in the trace. mw_mesh_oracle: new oldtool / fullredraw (50/50).

**SmoothAnimation (da494621).** The move's simulation @180068e30 calls @1800f9370 first (for a move the filter @180053640 passed):
SmoothAnimation = @1800f92f0 (settings +0x588 = -1, +0x690 = 0: N == 0, or SUM / N <= +0x590 (= 10) and AVG <= +0x590); when it is
first set (+0x18) or differs from the last (+0x19) the workpiece's slot 0x130 stamps every pending move ("SmoothAnimation is ...").
@180054640 -> @1800f9630 adds 1 to SUM for every Cut (filtered or not); Render's @1800f9640 makes AVG = SUM / N and SUM 0. N (+0) was 1
in every gdb run; where it is set is not decoded. Port: mw_field_smooth, MwField.stamp_all (CLI: every tool, as VOLUME; app:
vf_mw_stamp_all). This was buckle move 12's short-arc rc (12th move after the Render: SUM 11 > 10) and the chip-break's last rc
(mw_drill_oracle chipbreak / chipbreak_c, no longer known: 24/24).

**Oracles** (da494621): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 23/24 (helix_c known, 10.av).

**Per-part table** (app da494621, 22:25 build; scratch table.sh tab2; nails = the final field, every nail and id):

| part | port moves | "# ours" | DLL = port volume | rc diffs | nails differ |
|---|---|---|---|---|---|
| BRACKET4 | 23081 | 0 | 10123.1074 | 0 | 0 |
| buckle-v12 | 17145 | 0 | 5201.23438 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 0 | 26998.0996 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 0 | 446271.344 | 0 | 0 |
| PCR-RACK-96 | 2199 | 0 | 324959.469 | 0 | 0 |
| tramming-rod | 7821 | 0 | 41300.1211 | 0 | 0 |

**Next:** helix_c (a full-turn helix's trace end, @1802520e0 / @18024fbf0 / @1802504d0, 10.av); a stored op's peck 81 (needs
nc_post.c E_nci_mill_81's pecks: the posting agent's file, asked); bull nose (mwvSolidTorusIntersector, 10.y), Compare (vs the part's
solid), stock from solid / STL; the other local/test-parts mill parts through Verify; the general factory's cones / steps; the rest
of 10.ak (MW-10).

### 10.ax The op's holder on a profile tool; approx tools; the stock from a mesh; every local mill part through Verify (mw-engine-31, 2026-12-21; from mw-engine-30 8ada885a, master merged at a971280c)

**The op's holder on a profile's tool (590f60bf).** machsim @18083dc20 (types 0x17 / 0x18 via @18083d350 -> @18083daa0): @180372a00
makes a holder from the part of the profile above TPL; when the op has a holder @1803fabb0 (operator=: self check, @1802ad160, the
holder contour copied) replaces it, then @18083cca0(holder, 0, -TPL, x) -> @18083ce80 with flag 0 shifts the contour so its first
point's y is 0 (slot 0x10), @18083ecb0 makes x non-negative: the holder stands on TPL. mw_tool_add_profile's `hold` (a holder is
given: the profile above TPL is not refused), verify.c mw_holder_add, vf_tool_holder (VF_MW_PROF: mw_holder_solids from TPL).
mw_thread_oracle: new hold / holdxf / holdcone / holdtpl (+ _c) cases, 31/32 (helix_c known). thread-test.mcx-9: 56 ours -> 0, DLL
36355.7695 = port, rc / nails 0 diffs.

**Tools tp_build refuses (6edddcbf).** @1808357b0 builds the drill / end / ball / chamfer mill (cases 3, 10, 11, 12) from the op
tool's fields; only the profile tools (0x17 / 0x18) take GetProfile. So a tool whose outline tp_build refuses (approx: e.g. code 5,
ArborDiameter 0 with no arbor) goes through the port unless it is VF_MW_PROF. CLEARANCE PLANE (DLL 62.243454) and MULTI LEVEL
POCKETS (95.722168): 0 ours, = port. The trace's "# ours (reason)" (mw_no) and the tool line's tp / sl / oal / tpl / ad / type.

**Ball peek (6edddcbf).** RASTER / HORIZONTAL crashed in mw_cyl_peek: a mask's N counts rows from the first unclamped one
(@1804c8d40) while only in-field rows are stored; the peek copies min(n, cap) rows.

**Stock from a mesh (this commit).** Mastercam gives every stock to the engine through SetMesh (slot 9). GeoDispatcher slot 2
@1803ecd50: a box mesh (@18011a4c0) becomes the cube (@18018ad70); otherwise @1805a7690(mesh, workpiece, 1, ..) with
mwTriangleToHeightFieldRasterizer<mwvFieldWorkpiece::Rasterizer<2>> (vtable @180ab0cd8; ctor @1805d2130 -> @1805d2270: nx, ny,
x0, y0, (n - 1) / length per axis in doubles, the clamp +0xc0 = the workpiece's float +0x168 = the z length). Per triangle: skipped
when its three x (or three y) are equal (movmskps); the stored normal (+0xc) turned to z < 0, normalized by a double sqrt (a zero
normal kept: the else branch only sets a flag); the corners moved by minus the workpiece origin (@18011b590) in floats, then x / y
scaled in doubles; @1805a74b0 sorts by x then y, makes the scaled frame's normal; nz 0 draws nothing, |nx|, |ny| <= 1e-6 ->
@1805a67f0 (constant z of the first corner), else @1805a6d90 (z stepped by -nx/nz per column, -ny/nz per row, the row start
corrected when the lower edge's step differs from its integer part). Both: columns ceil(x0) .. ceil(x1) - 1 in two halves split at
the middle corner, rows from 32-bit fixed-point edges (floor + ceil(frac 2^32), DAT_180e58e30 = 2^32, carry on overflow), j from
yl + (frac != 0) to yu - 1 + (frac != 0). Slot 1 @1805d2580: a nail below z gets min(z, +0xc0), id -1, the normal negated, +0x14 0,
+0x18 -1, +0x1c u16 0, +0x1e 0, +0x20 -1; the workpiece +0x130 set -> @1802b67b0 (sub-volumes, volume box). Nails no triangle
covers stay empty (-2^31): the DLL's volume counts them too (TUTORIAL 7: -3.8e10 both; removed volume 0 in floats, as the DLL).
Port: mw_field_rasterize (mw_field.c), mw_field_from_mesh; verify.c keeps vf_stock_mesh's triangles (VF.mw_mesh; dropped by
vf_set_initial and for an open model) and builds the field from them; the trace writes the mesh as TRACE.stockN.stl (STL command).
New tools/tests/mw_stock_oracle.sh (cylinders, cone, wedge, sphere with pole triangles, stepped block, rotated box, two with cuts):
9/9 nails, normals, ids and volume = DLL. Our mesh of a solid is not Parasolid's faceting (Mastercam's), so a solid stock's nails
are the port's rasterization of OUR triangles: exact only for STL stock; flagged, not fitted. **Off by default** (MCAM_MW_MESH_STOCK=1
turns it on; the vtrace runs below used it): with it, misc vfopts_cyl (tramming-rod, cylinder stock from Backplot/Verify Options)
changes - removed 170141.36 -> 114688.00 mm3 (the field's float sum with the empty nails at -2^31, the DLL's own arithmetic), 16 ->
2 rapid warnings, collisions 2-3 -> 3-3 and 7718 -> 7717-7718 - and verify_test "cylinder Z: slot 10 x 5 across" reads 0 removed.
Open question for the user (report): which mesh stocks go through the port, and what volume to show.

**Oracles** (this commit): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 31/32 (helix_c), stock 9/9. postreg 0/16.

**Per-part table: the six parts** (app this commit): all 0 ours; DLL = port volume, rc diffs 0, nails 0: BRACKET4 10123.1074,
buckle-v12 5201.23438, NAKTO 26998.0996, PCR-RACK-56 446271.344, PCR-RACK-96 324959.469, tramming-rod 41300.1211.

**Per-part table: every other local mill part** (scratch vall.sh; "port" = CUT/ARC moves through the port, "ours" = moves left in
our engine, with mw_no's reason). Replays (DLL vs port) were run for the parts marked =: volume, rc and nails identical.

| part | port | ours | why ours |
|---|---|---|---|
| mine/A001 | 191 | 0 | |
| mine/bracket4-dashed | 23081 | 0 | |
| mine/buckle-v6 / v7 / v8 / v9 / v10 / v11 | 17395 / 17402 / 16115 / 16922 / 16477 / 16498 | 0 | |
| mine/buckle-v9-back, v10-back | 19, 27 | 0 | |
| mine/test-cube-10mm | 38 | 0 | |
| mine/thread-test (=) | 67 | 0 | (was 56: thread mill + op holder) |
| mill-downloaded/phaychuchim_cadcam | 19903 | 0 | |
| samples mill.mcam_8 | 0 | 404 | shoulder 0 (X8 tools: ShoulderDiameter 0; @180435e40 fails, what 2017's tool upgrade does is not decoded) |
| samples router.mcam_8 | 499 | 37 | shoulder 0 (same) |
| 2017 training: WCS_EX-0 88, CHGREC_EX1 41, CONTOURFINISH1 4159, STEEPSHALLOW 60640, RESTPASSES 38313, PARALLELSTEEP 60640, PROJECTBLEND 4648, LEFTOVER 19539, PROJECTLETTERS 5000, CONTOURFINISH 2400, ROUGHPROJNCI 234, PENCILSEAMS 1581, WATERLINE 13415, FINISHSCALLOP 1721, HORIZONTAL 334027 | | 0 | |
| CLEARANCE PLANE (=) / MULTI LEVEL POCKETS (=) | 204 / 51 | 0 | (were approx) |
| TUTORIAL 7 / TUTORIAL 7 METRIC (=) | 44483 / 54336 | 0 | (were "stock": solid stock) |
| Thread Milling (=) | 15 | 0 | (was "stock") |
| TUTORIAL 2 SWARF_METRIC | 78524 | 41606 | tooltype: bull (type 19) |
| TUTORIAL 2 SWARF | 56818 | 14203 | bull |
| CURVE 5 AXIS REVIEW | 25451 | 3715 | bull |
| RASTER | 334027 | 21846 | bull |
| BLOCK | 246 | 58 | tooltype: center drill (type 1), tap (type 4) |
| CONTROL HORN | 54 | 21 | center drill (type 1) |
| RESTMATERIAL | 0 | 5315 | outline (a flat end mill tp_build calls not simple; not investigated) |
| MULTIAXIS ROUGHING FALSE FLOOR | 0 | 7317 | tilted |

The rest of the training parts: no toolpaths stored, multiaxis-only, or a newer release; the pcr-sorter copies other than the
racks have no ops; Benchmark 3 / 4 (downloaded): INVALID NCI / no toolpath.

**Decoded, not ported.** Bull (mwvSolidTorusIntersector, vtable @180a99848; ~/mastercam-re/work/mw/v_bull.c, 60 functions):
@1804e0540 (vertical: masks as the ball; level along b @1804ebdb0, other @1804e5400; 3D @1804e13b0: the tube's polygon @1805c0fb0
with tol 0x36c9539c and 2 x the smaller cell, @1805c0fe0, caches @1805c3640 at +0x610 / +0x680 / +0x698); stamp @1804f1a60 (inner
disk R - rc via @1805bfdb0 with +0x5e0 / +0x5e4, outer R +0x5b0 / +0x5b4; masks B[1 - cur] +0x5e8 + (4 - cur) 8, A[cur] +0x5f0 +
cur 8; rows 0x18 bytes = 4 floats + a list of extra intervals: @1804f7680 / @1804f6a10, @1805c4060 not, @1805c3ab0 and); flat rows
@1804d4850 at z - rc (@1805c0e60), torus rows @1804ef110 with @1805c3490 (P, R - rc, rc, rc^2); block clip @1802f9c30 at z - rc;
slot 8 @1804f70a0 = z + rc. Fields +0x5b0 R, +0x5b4 R^2, +0x5b8 rc, +0x5bc rc^2, +0x5e0 R - rc, +0x5e4 its square, +0x5e8 cur.
machsim's bull conversion: case 0x13 mwBullMill @180376f90 (dia +8, holder, length, flute +0x290, arbor, corner +0x10, shaft
@180435e40(ShoulderDiameter, cutting depth), units). Center drill: case 1 mwCenterDrill @180378de0; tap: case 4 @18037d310.

**Next:** bull (the torus intersector above; the four training parts), center drill / tap conversions (BLOCK, CONTROL HORN), X8
tools with ShoulderDiameter 0 (question), RESTMATERIAL's outline refusal, helix_c, the general factory's cones / steps, Compare,
a stored op's peck 81 (nc_post.c), 10.ak's rest.

### 10.ay The bull end mill (mwvSolidTorusIntersector); the center drill / tap started (mw-engine-32, 2026-12-21; from mw-engine-31 d2d3ff99, master merged at 202d10a5)

**Bull (ported, f4bcfe2c + this commit).** viewer/mw_cut.c MW_BULL (mw_bull_init, mw_tool_add_bull): the variant @1804e0540 (swap) /
@1804e0940 (no swap): a vertical move (record +0x60 == 0) only the masks; level along b @1804ebdb0; level other @1804e5400 (two swept
bands of half width rc / 2 about R - rc / 2 (@1804c6a40), the middle band R - rc flat at z - rc, masks from LineSegments @1805c0c60 at
the start (dir) and the end (-dir), jrange R +0x5b0, block clip @1802f9c30 at r[2] - rc); 3D @1804e13b0 (the tube's polygon
@1805c0fb0 / @1805c0fe0, angles -pi/2..0 for dz >= 0 else pi/2..pi, points @1805c12f0 with sincos @1806ceb50, subdivision @1805c13b0 with
tol 0x36c9539c and 2 x the smaller cell; caches @1805c3640; outline @1805c1b00; lookup @1805c34d0; rows @1804ef430;
TorusConnection @1805c2e60 / @1805c18e0; masks @1804f5590; block clip at (m >= 0 ? r[2] : r[5]) - rc); then the torus stamp
@1804f1a60 at the start (inner disk R - rc @1805bfdb0 with +0x5e0 / +0x5e4, outer R; E &= X, disassembly) and cur ^= 1. Slot 5
@1804f71d0 the end stamp at rec + 3; slot 6 @1804f73e0 resets the four masks; slot 7 @1804f72d0 -> @1804f6210 / @1804f6590 rebuilds
B[1 - cur] in the new view (LineSegment for a level last move, TorusConnection for a 3D one); slot 8 @1804f70a0 z + rc. Rows are 0x18
bytes {lo, hi, hole lo, hole hi} + a list of extra intervals (MwIvl, at most MW_IVL_MAX 16): @1805c39e0 normalize, @1805c4060
complement, @1805c3ab0 and, @1804c92c0 the 4-float and, @1804c9000, @1803778c0, @1804f75f0, @1804f7740. Constants DAT_180e59ac8 =
pi/2; DAT_180ebbd20 / 24 taken as -FLT_MAX / FLT_MAX (initialized at run time; the file's bytes are not the values).
The collision-checked (shrunk) torus: @180339130's torus branch (v_fact.c l.0x1bd "Torus  diameter :"): R = (float)(R - rc + rc),
offset max(-0.99 R, ntol), diameter 2 off + 2 R, the corner max(rc + off, 0), DistToTip - off (coll_shrink); sib_make / the arc's
intersector take the unshrunk corner (rc0). A checked bull's feed (not a rapid's collision part): not compared (-1, as the ball's).
machsim case 0x13 (ms_toolconv7.c l.691-722): the shaft @180435e40(ShoulderDiameter, cutting depth) as case 10's, then mwBullMill
@180376f90(this, &dia, holder, &len, &flute, arbor, &corner (+0x10), shaft, units). Factory log: "Torus diameter :10 CornerRadius:2
DistToTip:0", the cylinder above it skipped ("diameter 10 <= 10"), the shaft "3x-Non CuttingEdge Cylinder diameter :10 DistToTip:5
Height:45" - the flute's diameter even with a wider shoulder (14): no cone, unlike the end mill's. verify.c: type 19 with 0 < corner <
R -> VF_MW_BULL (19; VF_MW_DRILL is 3 = MW_BULL, so a separate value), mw_cr in the tool key (MW_TK 23), trace "TOOLSB dia la flute sd
sl corner". Oracle: mwv_oracle.c TOOLSB (make_tool_shaft "BULL"); the CLI's TOOLSB (its TOOLS no longer matches "TOOLSB").
mw_field_cli's single tool (TOOL ...) now takes SmoothAnimation's change (@180068e30 -> @1800f9370: stamp the pending, every Cut
counts) as tool_move does: brnd7 / brnd23 (more than 10 moves) differed only by that.
tools/tests/mw_bull_oracle.sh: 41/41 (level / vertical / ramps / chains / view changes / arcs / helix, three tools, five random chains
with TOOL BULL; TOOLSB with shaft and arbor (CYL / PTS), three random chains; six rapid / holder cases with collisions).

**Oracles** (this commit): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 31/32 (helix_c), stock 9/9, bull 41/41. postreg 0/16. Suites (NOBUILD=1, verify_test
lathe_verify_test opdrag misc op stockmodel_ui_test horiz_test pencil_test): all pass but op's baseline area_tool_recalc x2; misc 0/217
(no golden change).

**Per-part table: the six parts** (app this commit): all 0 ours; DLL = port volume, rc diffs 0, nails 0: BRACKET4 10123.1074,
buckle-v12 5201.23438, NAKTO 26998.0996, PCR-RACK-56 446271.344, PCR-RACK-96 324959.469, tramming-rod 41300.1211. The other parts
of 10.ax's table: unchanged but the four bull parts below (only tool type 19 changed which moves reach the port).

**Per-part table: the bull parts** (vtrace with MCAM_MW_MESH_STOCK=1 as in 10.ax; replay DLL vs port: volume, rc, nails):

| part | port | ours | DLL volume = port | rc diffs | nails |
|---|---|---|---|---|---|
| TUTORIAL 2 SWARF_METRIC | 120130 | 0 (was 41606) | 516210.156 | 0 | 0 |
| TUTORIAL 2 SWARF | 71021 | 0 (was 14203) | 31.4347019 | 0 | 0 |
| CURVE 5 AXIS REVIEW | 29166 | 0 (was 3715) | 107.90712 | 0 | 0 |
| RASTER | 355873 | 0 (was 21846) | 78.6522522 | 0 | 0 |

(The first run had 157 / 30 / 1 / 188 moves "line engine": a rapid's collision part with the checked torus; ported above.)

**Center drill / tap (started, not ported).** Oracle commands TOOLCD (mwCenterDrill @180378de0(this (0xa8), &ArborDiameter,
holder, &ShoulderLength, &CuttingDepth, arbor, &TipAngle, &ShoulderAngle, &DrillDiameter, DrillLength by value, units): case 1,
l.229-262) and TOOLTAP (@18037d310(this, &dia, holder, &len, &flute, arbor, &(+0x10), &radius type, &(+0x20), (int)(+0x18), units):
case 4, l.312-330). mwCenterDrill: @180436070 (the revolved tool: dia > 1e-12 else 0x889, flute > 1e-12 else 0x88a, 0x88b) then
@180379590: +0x88 tip, +0x90 shoulder angle, +0x98 drill dia, +0xa0 drill length; checks @1803797a0 (tip in [1, 180], 0x841),
@1803796c0 ((dia / 2) / tan(tip / 2 deg) <= len + 1e-6, 0x840), @180379750 (shoulder angle in [1, 180], 0x842), @180379660 (0 <= drill
dia <= +0x50, 0x8e7). Factory log for TOOLCD 10 30 10 118 60 3 4: "Cone TopDiameter :3 BottomDiameter1.9999999e-005
ConeHeight:3.004303 DistToTip:0", "Cylinder diameter :3 DistToTip:3.004303 Height:0.9956969" skipped, "Cone TopDiameter :10
BottomDiameter3 ConeHeight:6.0621777 DistToTip:0.9956969" (= 3.5 / tan 30: the shoulder half angle), "Cylinder with height
-0.00062 dropped". The tip cone's height (3.0043, not 1.5 / tan 59 = 0.901) and the shoulder cone's DistToTip (0.9957, not 4) are
not explained yet: the center drill's profile (its vtable @180d226a8 slots) is next to decode. TOOLTAP 8 40 15 0 0 0 1 threw
mwcadcamException (arguments not valid; the meaning of +0x10 / +0x18 / +0x20 for a tap still to read from @18037d8c0's checks
@18037d7b0 / @18037daa0 / @18037da10).

**Next:** the center drill's profile and the tap's checks (BLOCK, CONTROL HORN), then mesh stock (STL on), X8 ShoulderDiameter 0,
RESTMATERIAL, helix_c, the general factory's cones / steps, Compare, peck 81, 4/5-axis, 10.ak's rest.

### 10.az The center drill and the tap through the port; STL mesh stock on; the tap's holder; RESTMATERIAL; a stored op's peck 81 (mw-engine-33, 2026-12-21; from mw-engine-32 3bfafbf4, master merged at 00e1e5ab, post-lnci-20 merged at 1d83f8cf for 55145850)

**Center drill (ported).** machsim case 1: @180378de0(this, &ArborDiameter, holder, &ShoulderLength, &CuttingDepth, arbor,
&TipAngle, &ShoulderAngle, &DrillDiameter, DrillLength, units) -> @180436070 (the revolved tool: dia = ArborDiameter > 1e-12 0x889,
flute = CuttingDepth > 1e-12 0x88a, flute <= len + 1e-12 0x88b; @180436580 +0x50 dia, +0x58 flute, +0x60 len) and @180379590 (+0x88
tip, +0x90 shoulder angle, +0x98 drill dia, +0xa0 drill length; checks @1803797a0 tip in [1, 180] 0x841, @1803796c0 (AD / 2) /
tan(0.017453292519943295 tip / 2) <= SL + 1e-6 0x840, @180379750 shoulder angle in [1, 180] 0x842, @180379660 -1e-12 <= dd <= AD +
1e-12 0x8e7). The op tool's Diameter is not passed (BLOCK's center drill: Diameter 0.125, ArborDiameter 0.25: the engine's radius is
0.125). mwverifier: mwCtrDrill (vtable @180ab96f8) accept @180605e90 -> visitor slot 32 @18070a7e0 -> slot 54 @180706e70: R = dia / 2;
h1 = R / tan((tip / 2) pi / 180) (the full radius: 10.ay's unexplained 3.0043 = 5 / tan 59); the cones: @180704ab0 (1e-5f, dd / 2,
h1, from 0) when |h1| > 1e-12, the cylinder (dd / 2, dl - h1, from h1) (skipped: no wider), h2 = (R - dd / 2) /
tan((sha / 2) pi / 180), the cone (dd / 2, R, h2, from dl - h1) when |h2| > 1e-12, the cylinder (R, flute - dl - h2, from h2) (skipped
/ dropped); the old 3x factory @180339130 as the drill's (cone solids, cylinder skip l.0x223 / drop l.0x1a9). verify.c VF_MW_CDRILL
(101), mw_cd = {h1, h2, dd, dl}; trace "TOOLCD 2R la flute tip sha dd dl"; oracle / CLI TOOLCD. tools/tests/mw_cdrill_oracle.sh
19/20 (deep_c known: see the residual below).

**Tap (ported, rad type 0 / 2).** machsim case 4 @18037d310 / case 5 @18037ca70(this, &dia (+8), holder, &len (+0x2a0), &flute
(+0x290), arbor, &corner (+0x10), &radius type (+6: 0 / 1 / 2, else 0x83d), &tip (+0x20), (int)(+0x18), units); @18037d8c0 stores
+0x88 corner, +0x90 radius type, +0x98 tip, +0xa0 (+0x18); @18037d7b0 types 0 / 2 -> corner 0, type 1 with |corner| <= 1e-6 -> type 0;
@18037daa0 tip in [1, 180]; @18037da10 (dia / 2) / tan(tip / 2) <= len + 1e-6. mwverifier mwTapRH / LH accept @18060a270 / @180609d90
-> visitor slots 19 / 20 (default @1805fd1a0) -> slot 39 @180709be0 throws "mwTool2PrimitiveConversionFactory: Not Implemented" ->
mwvMoveIntersection.cpp l.603 "Using new general intersectors": the walker's sweepers -- element 1 the point's cone (0 -> R, h = R /
tan(tip / 2)) and the cylinder to the flute; element 2 the cylinder R from the flute to len; element 3 the arbor; element 4 the holder
(log "Sweeper: cylinder (r=25, distToTip=30, height=10)" ... "tool-element 4 offset -0"). A 180 degree point: h = 2.4e-16, the walker's
disk classifier @1805c43c0 (not tiny, h < |rb - rt|, |h| <= t - t / 10; walker type 0 makes nothing: mw_sw_disk) -> only "cylinder
(r=4, distToTip=0, height=15)" (BLOCK's tap). The walker's other classifier @1805c4460 (cylinder: |rb - rt| <= h + 1e-6 and |rb - rt|
<= t or <= 1e-5 max(|h|, |rb|, |rt|)) decoded, not ported (our cylinders are exact). verify.c VF_MW_TAP (102), mw_ch = h; trace
"TOOLTAP d la flute 0 0 tip 0"; the holder (mw_hold <= 16 solids) through mw_tool_add_holder_gen (mw_cut.c: the holder's solids as
sweepers of one element, checked with tolerance 0); CLI TOOLTAP with HOLDER the same. Radius type 1 with a corner (the contour
polygonized: "Polygonized geometry has 2 lines. Tolerance used: 0.037", several cones): not ported (mw_no). tools/tests/mw_tap_oracle.sh
20/22 (t180 / hold / holdx added; deep_c, rt2_c known).

**Residual (center drill / tap, also the drill):** a plunge then a level move at depth with the checked shaft: the cone's nails tie;
the DLL keeps the plunge's id (4), the port the second move's (8); heights / normals equal. Pre-existing (TOOLDR 10 30 10 118: 3 nails).

**Mesh stock (STL on).** cui_verify.c sets VF.mw_mesh_stl for stock shape "STL file" (not a solid): verify.c takes the mesh for it
without MCAM_MW_MESH_STOCK. Solid / cylinder stock: their faceting (Parasolid / Mastercam's) not decoded: off. Removed volume for a
mesh stock: mw_field_volume_covered (ours: the nails' covered volume, the -2^31 nails skipped; Mastercam shows no stock volume: slots
243 / 244 have no caller in machsim / mcverify / mwverifiergui, only mwsimstreammanager forwards at @1800f5a3d / @1800f5a8d). No misc /
verify scene uses STL stock (no golden change).

**RESTMATERIAL (0 ours).** Its 0.75 end mill (TlShankType 0, NeckDiameter 0.75) was refused by our outline test (simple 0). machsim
builds end / ball / chamfer / bull mills and drills from the op tool's fields (@1808357b0 cases 3, 10, 11, 12, 19); NeckDiameter /
TaperLength reach the engine only through the arbor contour of shank types 1 / 2 (@18084a820, 10.ah): VfTool.mw_fields (shank type 0)
lets such a tool into the port.

**A stored op's peck 81.** 55145850 (post-lnci-20, merged): a stored NCI 81 / 100 comes as NCM_DRILL with its 81's cycle values;
verify.c mw_drill_cycle expands it as for a generated op (BLOCK op 5: cycle 1, peck 0.1, 0.15: replay = DLL). The stale comment
("Backplot's four moves") corrected.

**CLI fix.** mw_field_cli's ARC now sets the move's rapid mode (RAPID) and tolerances as CUT does (a feed arc after a rapid CUT was cut
as a rapid: "kernel not ported" in BLOCK's replay).

**X8 tools (mill.mcam_8, router.mcam_8): not ported, question.** Their TlMgr archives have pre-X9 schemas (TlAssemblyItem 6, TlTool
12 / 14) our reader refuses (tlmgr_parse.py asserts 7), so the tools come from the TL_ID op tool with +0x470 ShoulderDiameter 0.
TlToolMill::SetFromOldTool @180841d00 copies +0x470 as is; GetDataFromLegacy @18083fbd0 sets +0x818 from TlTool::GetLegacyTool
@180754540 (-> @18074f720) legacy offset 0x58; TlToolMill::Serialize @1808410f0's DeserializeV1..V12 (mccore_deserialize.c
l.18047-22793) write no +0x818. Needs the old-schema archive decoded (TlMgr v6) to know Mastercam's ShoulderDiameter there.

**Oracles** (this commit): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 31/32 (helix_c), stock 9/9, bull 41/41, cdrill 19/20 (deep_c), tap 20/22 (deep_c, rt2_c); oracle_record.sh
runs the two new ones. postreg 0/16.

**Per-part table: the six parts** (app this commit): all 0 ours; DLL = port volume, rc diffs 0, nails 0: BRACKET4 10123.1074,
buckle-v12 5201.23438, NAKTO 26998.0996, PCR-RACK-56 446271.344, PCR-RACK-96 324959.469, tramming-rod 41300.1211.

**Per-part table: this item's parts and the bull parts** (vtrace, MCAM_MW_MESH_STOCK=1; replay DLL vs port):

| part | port | ours | DLL volume = port | rc diffs | nails |
|---|---|---|---|---|---|
| BLOCK | 399 | 0 (was 58) | 6.01452732 | 0 | 0 |
| CONTROL HORN | 75 | 0 (was 21) | 22.5378323 | 0 | 0 |
| RESTMATERIAL | 5315 | 0 (was 5315) | 12.8424168 | 0 | 0 |
| TUTORIAL 2 SWARF_METRIC | 120130 | 0 | 516210.156 | 0 | 0 |
| TUTORIAL 2 SWARF | 71021 | 0 | 31.4347019 | 0 | 0 |
| CURVE 5 AXIS REVIEW | 29166 | 0 | 107.90712 | 0 | 0 |
| RASTER | 355873 | 0 | 78.6522522 | 0 | 0 |

Of 10.ax's table only mill.mcam_8 (404) / router.mcam_8 (37) (X8, question) and MULTIAXIS ROUGHING FALSE FLOOR (7317, tilted) stay ours.

**Next:** X8 (answer needed), helix_c, the tap's corner (radius type 1, the polygonized contour), the id tie above, the walker's
cylinder classifier, the general factory's cones / steps, Compare, 4/5-axis (MULTIAXIS ROUGHING FALSE FLOOR), solid / cylinder stock
faceting, 10.ak's rest.

### 10.ba X8 tools from the old TlMgr schemas; a mesh stock shows no volume; machsim's cylinder mesh decoded (mw-engine-34, 2026-12-21; from mw-engine-33 3874a2cd, master merged at 9bda9084)

**1. X8 tool library (answer (a), done, bf6cd625).** Mastercam 2017 opens an X8 part's TlMgr archive with each level's old
DeserializeVn: TlAssemblyItem 6, TlTool 12 (= V11 + a CString; V11 calls TlTool::SetOpToolInfo @180754ef0 on the 0x288 block),
TlToolMill 9 @18083c200, TlToolEndmill 4 @180766110, TlToolDrill 2 @18075dd50, TlHolder 3 @180727b20 (a TlProfile / TlCoolant read
as objects). The lambdas' members were resolved with LambdaCalls.java (formats/part_tools.md 14 has every field). V9 reads +0x818
ShoulderDiameter from the stream (lambda 2da94438) and then calls **TlToolMill::CleanUpPoorlyDefinedTools(false, true)** @180834d00:
MCToolType 10 / 11 / 19 -> ShoulderDiameter = Diameter, SL = max(SL, FL), NeckDiameter = ShoulderDiameter (18: the lollipop SL
rule); then the shank-type rule (tol_exref). V10 @1808351b0 / V12 @180837aa0 call it (false, false) (mccore_deserialize.c l.18739 /
l.20112): now applied too. postreg 0/16, misc 0/217; **op goldens: 5 blessed** (gen_optirough, op_keep_failed_3d, op_sld_part_face,
rt_post_b11_stored, tree_regen_comment): BRACKET4's T4 is stored with shank type 1 and taper length 0, which Mastercam's V12 reader
turns into type 0 (the rule the holder builder already used); the only change is shank_type=1 -> 0 on that TOOL line. mill.mcam_8: 404 ours -> 0, DLL 11.3253317 = port; router.mcam_8: 37 ours -> 0, 536 port moves, DLL
9.112813 = port; rc / nails 0 diffs. The writer still refuses the old schemas (a tool edit on an X8 part is not written, as before).

**2. Stock faceting (partly).** Cylinder: decoded (scratch mw34/cyl d1..d8, a1..a3; a subagent's decode, checked against the
decompiles): mcverify FUN_18003dad0 -> machsim stock interface slot +0x10 FUN_1801985c0 ("UBVS::SetStockCylinder lenght= radius=
axis=") -> FUN_1801a25a0 (+0x60 radius, +0x50 length, +0x38 axis, +0x20 base, +0x58 inner radius) -> FUN_180191730: profile [R, 0]
[R, H] (hollow: [ri, 0] [R, 0] [R, H] [ri, H] [ri, 0], mode 0), step 360 / n (n = FUN_1803bcf30 = vfo_rev_segments), FUN_1800d10b0
sections **k = 1 .. N - 1 only** (N = (int)(360 / step); no 0 degree section: the last section joins the k = 1 one, one side spans two
steps; N = n - 1 for n in {169, 237, 255, 338, 339}), FUN_180326900 rotation (degrees * 0.017453292519943295, m0 = (ax ax) d + c ...)
applied by FUN_1800b4d90 -> (r c, r s, z ((1 - c) + c)); FUN_1800c51f0 mode 3: per section pair (wrapping) (A0, N0, C0), (C0, N0,
C1), (N0, N1, C1), (A1, C1, N1) (FUN_1800c4200 emits (p1, p3, p2)), FUN_1800c3d10 drops triangles with two corners within 1e-12;
the weld @1800d7820 sorts / renumbers vertices (values kept); frame FUN_180191600 / FUN_1802f69f0 (+z identity, +x 90 about (0, 1,
0), +y 90 about (-1, 0, 0), (((x m0 + 0) + y m1) + z m2) + m3), + base FUN_180191e50; all double. Port: cui_vfopts.c
vfo_cyl_machsim (307f701f) for the Backplot/Verify Options cylinder, **only with MCAM_MW_MESH_STOCK=1**: mcverify's SetMesh side
(where the doubles become floats; assumed a cast) is NOT DECODED. tramming-rod, the misc vfopts_cyl script with MCAM_MW_MESH_STOCK=1:
1396 triangles (n 350), 7712 port moves, 0 ours, DLL = port (both -2.02411147e+11: the empty nails). Not done: the Stock Setup
cylinder (GetStockSetupValuesInForUBVS -> the same FUN_18003dad0 path, by simulator.md 15.3; it still uses the shaded model), the
float conversion, turning it on. Solid stock: Mastercam hands machsim the part solid's triangles (simulator.md 15.3 "Solid: the part
solid's triangles"); their faceting is Parasolid's (not available here: our OCCT mesh differs) - question.

**3. Mesh stock volume (done, bf6cd625).** Mastercam Simulator shows no stock / removed volume at all: no "volume" text in ubvs
(mainwindow.baml and the rest of the decompiled ubvs, ~/mastercam-re/dotnet/ubvs), in the Verify help (whbackplotverify.chm: no
topic mentions a volume), in mwverifiergui / mcverify / machsim resources (machsim_res only "Stock volume is too small to display.
Increase the stock volume or decrease the STL tolerance."); mwverifier slots 243 / 244 have no caller there (10.az). verify.c
vf_stock_mesh_field; cui_verify.c vf_status: a mesh stock's status line is "N rapid-collision warning(s)" with no "removed". (Box
stock: Mastercam shows none either - the "removed" there is ours; question.)

**Not started:** 4 Compare, 5 4/5-axis (MULTIAXIS ROUGHING FALSE FLOOR: the courseware copy at "Multiaxis Professional Courseware
Files" has no ops; 10.ax's 7317 came from another copy), 6 helix_c / tap corner / tied nail / general cones and steps, the rest of
10.ak.

**Oracles** (this commit): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 31/32 (helix_c), stock 9/9, bull 41/41, cdrill 19/20 (deep_c), tap 20/22 (deep_c, rt2_c). postreg 0/16.

**Per-part table: the six parts** (app this commit): all 0 ours; DLL = port volume, rc diffs 0, nails 0: BRACKET4 10123.1074 (23081
port moves), buckle-v12 5201.23438 (17145), NAKTO 26998.0996 (15463), PCR-RACK-56 446271.344 (1734), PCR-RACK-96 324959.469 (2199),
tramming-rod 41300.1211 (7821).

**Per-part table: the X8 parts, the earlier items' parts, the bull parts** (vtrace, MCAM_MW_MESH_STOCK=1; replay DLL vs port):

| part | port | ours | DLL volume = port | rc diffs | nails |
|---|---|---|---|---|---|
| mill.mcam_8 | 404 | 0 (was 404) | 11.3253317 | 0 | 0 |
| router.mcam_8 | 536 | 0 (was 37) | 9.112813 | 0 | 0 |
| tramming-rod, Options cylinder (vfopts_cyl script) | 7712 | 0 | -2.02411147e+11 | 0 | 0 |
| BLOCK | 399 | 0 | 6.01452732 | 0 | 0 |
| CONTROL HORN | 75 | 0 | 22.5378323 | 0 | 0 |
| RESTMATERIAL | 5315 | 0 | 12.8424168 | 0 | 0 |
| TUTORIAL 2 SWARF_METRIC | 120130 | 0 | 516210.156 | 0 | 0 |
| TUTORIAL 2 SWARF | 71021 | 0 | 31.4347019 | 0 | 0 |
| CURVE 5 AXIS REVIEW | 29166 | 0 | 107.90712 | 0 | 0 |
| RASTER | 355873 | 0 | 78.6522522 | 0 | 0 |

**Next:** the Stock Setup cylinder through vfo_cyl_machsim; mcverify's SetMesh float conversion (then the cylinder on by default);
Compare (mwvWorkpieceComparer / mwvTargetComparisonHandler, ubvs twStockCompare); 4/5-axis; helix_c; the tap's corner; the tie; the
general factory's cones / steps; 10.ak's rest.

### 10.bb The stock mesh's float cast; the cylinder on (Options + Stock Setup); MW-VOL; MW-SOLID (mw-engine-35, 2026-12-21; from mw-engine-34 e1e25033, master merged at e568e91c)

**1. machsim's SetMesh conversion (decoded) and the cylinder on.** The stock mesh machsim builds (mwTMesh<double>, kept in
mcamMachSimParams: UBVS::SetStockCylinder FUN_1801985c0 -> listener slot +0x258 = FUN_180155870 -> mcamMachSimParams::SetStock)
becomes the engine's floats in FUN_18024ebf0: per spindle (spindleInfo 1 / 2) FUN_18017a420(stocks, name, mesh) ->
FUN_18017b240 (a new mwTMesh<float>, FUN_18031fe60, the double mesh's units) -> **FUN_180178a80**: every point and every triangle
normal component by cvtpd2ps (@180178cb6 / @180178cc4 / @180178cd2, @180178d25 ..: round to nearest = a C (float) cast), the indices
copied; then FUN_180387840 keeps the mesh only when a triangle's half cross product exceeds 1e-6 (tiny components below FLT_MIN
zeroed). verify.c's `(float)tri[k]` is the same cast. mcverify's side (decoded): FUN_180029e80 shape 1: "centred" (+0xc6) sets the
box's other two coordinates to -1 .. 1; FUN_180028420 puts both ends on the centre of the other two coordinates (diameter +0x470 = 0
-> twice the corner's distance), the diameter at least nc_tol; FUN_18003dad0(base = min, direction (max - min) / |max - min|, length
|max - min|, inner 0, radius diameter * 0.5). Stock Setup: GetStockSetupValuesInForUBVS @18002e8e0's box (origin - world_to_view(plane
origin) .. + length along the axis, +- diameter / 2; |diameter| at +0x270). Port: `cui_vfopts.c vfo_cyl_stock` (Options cylinder and
Stock Setup cylinder in the Top stock plane; another stock plane keeps the shaded model, Mastercam does not rotate the origin there);
verify.h `mw_mesh_mc` (was mw_mesh_stl) lets the field come from it **without MCAM_MW_MESH_STOCK**. tramming-rod, Options cylinder
(misc vfopts_cyl script): 7712 port moves, 0 ours, DLL = port; Stock Setup cylinder (dia 51, length 162, axis X, origin -5 0 0): 7712,
0 ours, DLL -2.12318061e+11 = port, rc / nails 0 diffs.

**2. MW-VOL (done).** cui_verify.c vf_status: "N rapid-collision warning(s)" for every stock (box, lathe too); the scripts' simdump /
stockmodel lines keep vf_removed (diagnostics). simwin.cpp comment updated.

**3. MW-SOLID (done).** mcverify FUN_180029bc0 (shape 2) -> FUN_18002e400 / FUN_18002e260: wr_stl(tol, %TEMP%\STL_stock_for_<part>.stl,
"..", the solid's idn, ..) with tol = 0.001 in / 0.02 mm (raised to nc_tol) -> mcgeomsld sld_to_stl -> ps_stl_output -> Parasolid
PK_TOPOL_render_facet with FUN_180052730's PK_TOPOL_facet_mesh_o_t: max_facet_sides 3 (+0x20), max_facet_width 1000 m (+0x38),
curve_chord_tol tol (+0x48, in metres), curve_chord_max 1000 m (+0x58), curve_chord_ang pi / 2 (+0x68), surface_plane_tol tol (+0x78),
surface_plane_ang 1.0 rad (+0x88); FUN_18003e050 hands machsim the file. Ours (approved approximation, user decision MW-SOLID):
occt_mesh.cpp `occt_mesh_xt_stock` = BRepMesh with Deflection = chord tol, Angle = pi / 2, DeflectionInterior = plane tol,
AngleInterior = 1.0 (model units); cui_vfopts.c `vfo_solid_stock_tris` (Options solid and Stock Setup solid); a solid OCCT does not
mesh whole (a face left out) keeps the display's facets and our engine. BRACKET4, Stock Setup solid (stockplanes st_verify_solid):
11171 port moves, 0 ours, DLL -8.23191536e+11 = port (the uncovered nails), rc / nails 0 diffs. NOT Parasolid's triangles: a
volume / nail comparison with Mastercam's own run is not possible here.

**Goldens** (blessed, per scene): op 93 scenes, the TOOL lines' true_len only (word diff: 152 true_len words, nothing else); misc 42 scenes the status line's "removed X mm3/in3, " only (MW-VOL; checked by a normaliser: no
other difference); misc vfopts_cyl: the Options cylinder now machsim's mesh through the port (rapid warnings 16 -> 2, the collision
rows 2-3 -> 3-3 and 7718 -> 7717-7718, the diagnostics' removed 170141.36 -> 166472.98; the replay of its trace = DLL); stockplanes
st_verify_cyl / _cyl_x / _iso / _nostock / _stl / _stock: MW-VOL only; st_verify_solid: MW-VOL and 0 -> 1 rapid warning (the solid
stock through the port, replay = DLL); mgs_bracket4 / st_regen: shank_type=1 -> 0 on BRACKET4's T4 (10.ba's V12
CleanUpPoorlyDefinedTools rule; the stockplanes suite was not run there). Not blessed (not this branch's, binary): stockplanes
gp_newop_seq.gpseq.mcx-9 (no golden file), mgs_arrowtop_x9.mgs_atx.mcx-9.

**Looked at, not changed:** helix_c: the sweep helix's end frame (mwvSweepHelixToolTrace slot 2 = @18008e4f0) is the port's
arc_chords end already; the DLL hits @18008e4f0 10x, @1802520e0 4x, @1802504d0 79x on the case (mwv_callmap): the difference is not
the end - next: the order / pre-stamp of the checked shaft on that arc. Compare: mwverifier's map - mwCutSimDecorator slots 51-57 /
79-80 (SetTarget @18001dd90, SetTargets @18001dea0, SetTargetTolerance @18001de40), SetDeviationOffset, Verifier::
mwvTargetComparisonHandler::CalculateDeviations / CalcDistance, mwvGEDistanceProxyCreator::CreateFromComparer ->
mwvGEDistanceProxy_3ortho (vtable @180a3d268) / _FieldDistTool (@180a3d258), mwvWorkpieceComparer (@180a67aa8); nothing decoded yet.

**Oracles** (f06bcb0c): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 31/32 (helix_c), stock 9/9, bull 41/41, cdrill 19/20 (deep_c), tap 20/22 (deep_c, rt2_c); recorded
(oracle_record.sh). postreg 0/16. Suites (NOBUILD=1, verify_test lathe_verify_test opdrag misc op stockmodel_ui_test horiz_test
pencil_test save_reopen_test): all rc 0 but misc 43/217 (blessed, above) and op 2/1208 (area_tool_recalc x2, the baseline);
stockplanes 11/211 (9 blessed, 2 binary not this branch's).

**Per-part table** (app f06bcb0c, vtrace WITHOUT MCAM_MW_MESH_STOCK from now on; replay DLL vs port):

| part | port | ours | DLL volume = port | rc diffs | nails |
|---|---|---|---|---|---|
| BRACKET4 | 23081 | 0 | 10123.1074 | 0 | 0 |
| buckle-v12 | 17145 | 0 | 5201.23438 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 0 | 26998.0996 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 0 | 446271.344 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 0 | 324959.469 | 0 | 0 |
| tramming-rod | 7821 | 0 | 41300.1211 | 0 | 0 |
| tramming-rod, Options cylinder (vfopts_cyl script, now default) | 7712 | 0 | -2.02411147e+11 | 0 | 0 |
| tramming-rod, Stock Setup cylinder (new) | 7712 | 0 | -2.12318061e+11 | 0 | 0 |
| BRACKET4, Stock Setup solid (st_verify_solid, MW-SOLID OCCT mesh) | 11171 | 0 | -8.23191536e+11 | 0 | 0 |
| mill.mcam_8 | 404 | 0 | 11.3253317 | 0 | 0 |
| router.mcam_8 | 536 | 0 | 9.112813 | 0 | 0 |
| TUTORIAL 2 SWARF_METRIC | 120130 | 0 | 516210.156 | 0 | 0 |
| TUTORIAL 2 SWARF | 71021 | 0 | 31.4347019 | 0 | 0 |
| CURVE 5 AXIS REVIEW | 29166 | 0 | 107.90712 | 0 | 0 |
| RASTER | 355873 | 0 | 78.6522522 | 0 | 0 |
| BLOCK | 399 | 0 | 6.01452732 | 0 | 0 |
| CONTROL HORN | 75 | 0 | 22.5378323 | 0 | 0 |
| RESTMATERIAL | 5315 | 0 | 12.8424168 | 0 | 0 |

(A mesh stock's DLL volume counts the uncovered nails at -2^31, as the engine's; the nails compare equal.) Still ours:
MULTIAXIS ROUGHING FALSE FLOOR (7317, tilted; local/test-parts/emastercam-training-all/2017/Mastercam 2017 Handbook Volume 3
Files/, scratch mw31 a5/t13); the st_verify_cyl scenes' library FLAT END MILL - 10 (refused "outline", simple 0: a neck the port's
outline test does not take - a tool-type item).

**Next:** Compare (the map above); 4/5-axis (FALSE FLOOR); helix_c (the checked shaft's order on a full turn); the library end mill
with a neck (st_verify_cyl, outline refusal); the tap's corner; the id tie; the general factory's cones / steps; a cylinder in another
stock plane (Mastercam's unrotated origin); 10.ak's rest.

### 10.bc A cylinder in any stock plane; library tools' TruePhysicalLength; Compare through the port (mw-engine-36, 2026-12-21; from mw-engine-35 63769f09, master merged at 8946034e)

**1. Stock Setup cylinder in a non-Top stock plane (answer (a), done).** GetStockSetupValuesInForUBVS @18002e8e0 (sim_decomp/exports.c
l.452-497): the box is the origin (+0x1248..) minus world_to_view(plane origin +0x8f8, +0x8aa) - 0 for the system planes
(stock_supported) - along the axis index +0x126c for the length, +- diameter / 2 across; the stock view +0x8aa rotates nothing else.
So every stock plane's cylinder goes to Verify unrotated (cui_verify.c vf_stock_setup: the `F.stock_vno <= 1` test dropped), through
FUN_180029e80 -> machsim's mesh (vfo_cyl_stock) and the port, as Mastercam; the main window still draws it rotated.

**2. Library tools: TruePhysicalLength (found with item 4).** The st_verify_cyl scenes' FLAT END MILL - 10 (mill_mm.tooldb: TlShankType
1, TaperLength 0.6036, ShoulderDiameter 9.5, ArborDiameter 10, OAL 72, SL 32) was refused "outline" because our .tooldb reader left
true_len 0 (arbor contour L - SL < 0 -> mw_arb -1). Mastercam's TlToolMill row reader FUN_1807dd800 sets OverallLength into +0x7f0
AND +0x870 TruePhysicalLength (toollib.c's LT-1 comment; 10.ar): toollib.c load_tooldb now sets true_len = oal. The tapered arbor
contour of @18084a820 (shank type 1: (SD/2, 0) (AD/2, TL) (AD/2, L - SL)) is then built by the port's existing mw_arb 2 path.

**3. Compare (decoded; the nails ported; the colour lookup ported; the display's wall colours NOT matched).** Decode notes (scratch
mw36/cmp/compare_decode.md, dumps b1..b9.c, t1..t3.c):
- Managed side: picking a target -> McamVerification.SetTarget(mesh) -> slot 51 SetTarget(mesh, bTryToCloseBorders = true)
  (@18001dd90 -> mwvEngine_SetTarget @180065d70 -> SetTargets @1800662a0 -> handler @180141770 -> mwvWorkpieceComparerFactory
  @1803be7d0 -> mwvFieldWorkPieceComparerDistTool @1803beef0, a thread @1803c2610: "Pulldown" @180475b70 (NOT DECODED, not applied),
  the closest-point kd-tree @1803be0a0, the ray tester @1803bf0f0). Refresh: slot 60 SetDeviationOffset(StockToLeave); then
  UpdateColorScheme: SetDrawMode(13) (type 16), scheme Clear + Add(EndValue, colour) per StockCompareColors entry. Slot 80
  SetTargetTolerance ends in SetCuttingTolerance (@18005da90): no role in Compare.
- Per nail (@1803bffa0, all nails by CalculateGougeExcess slot 58 / CalculateDeviations @1803c0800 in 4 x 4 blocks walked in a
  Hilbert order; lazily per drawn vertex @1801b5c60): no height -> 0; else, while its +4 word is -1 (every cut resets it),
  CalcDistance @1803bf830 at P = (ix dx + x0, iy dy + y0, z0 + h): P.z <= z0 + 1e-6 -> NaN (mesh colour); d = the closest target
  point (@1808920f0 -> kd-tree @180891280 -> per triangle @1808873a0 with the record @18088abc0, all float; a distance <= 1e-6 -> 0;
  the search starts from the thread's last closest point + 1e-6); s = the vertical ray (@18058a6a0: an N x N grid, N = min(100, 1 +
  (int)(0.8 sqrt(triangles))), Moller-Trumbore @18058bb70 with (0, 0, -1)); dir = (C - P) / d (d 0: the face normal); a horizontal
  dir with d < tol (wp +0x94 = the workpiece's precision, as 10.w's arc converter; the oracle prints 0.5 / 0.37 at PRECISION 0.5 /
  0.37): two side probes at P +- dir tol, the mean of their ray values when P is above the surface and both are below; else +d when
  s >= 0 (on / above the highest target surface under P, or none), -d below. Packed @18005eb50 (a 1-5-19 float << 7 | target id;
  unpack @1800b49f0).
- Colour (@1801b42d0 case 0x10): v = unpack - scheme +0x30; the first entry when v <= end[0], else the k with end[k-1] < v <= end[k],
  past the last the last; -1 / NaN -> the mesh colour; alpha = the mesh colour's. The offset at +0x30 is DeviationOffset: the
  oracle's colours and triangle count change with SETF 60 0.5, and the port's triangle count equals the DLL's only with the offset
  applied (6676 vs 6628).
- Port: mw_mesh.c `mw_target_build` (the ray grid, the per-triangle records), `mw_field_deviations` (the Hilbert walk, the warm
  start, CalcDistance, the pack), mw_scheme_colour type 16; the closest-point kd-tree replaced by an exact ring search over the ray
  grid (same smallest distance; ties may pick another triangle). App: verify.c mw_mesh_out takes draw mode 13 with the applied bands,
  Stock to leave and the target (VF.mw_cmp_*) while the port's field holds the stock; cui_verify.c vf_push_mesh sets them (our
  engine's columns keep the old vertical rule).
- Oracle: `peloader --mwv` TARGET file.stl / TBOX box (slot 51 with true; prints wp +0x94) and GOUGE (slot 58);
  mw_field_cli the same; tools/tests/mw_compare_oracle.sh: 6 of 15 identical, 9 known (below).
- NOT matched: (a) the remaining nails differ by <= 6.1e-5 (relative <= 1.2e-4), never in sign (cone 178 / 4941 nails, sphere 22,
  rot 34, cyl 19, odd 17 / 9408, wedge 5); neither the warm start nor the block order changes them - the Pulldown pass and the
  kd-tree's pruning are the suspects (not decoded). (b) The type-16 display mesh: the same triangle count, but the DLL's vertices
  (and their colours) differ from the port's (render files: e.g. 108 vs 174 vertices in the first batch; more walls in the band
  colours here) - how the slow-type mesh builders (@1802d2e60 / @1802d3950 / @1802d5dd0) colour wall and bottom vertices for type 16
  is not decoded. (c) "Workpiece" as the target: Mastercam's tessellation of the part (Kinematics.Workpieces) is the display's facets
  here (MW-SOLID's OCCT mesh not yet used for it).

**4. The library end mill with a neck / taper (done).** With item 2's true length the tool's arbor contour (shank type 1, mw_arb 2) is
built; vf_tool then marks it mw_fields (verify.c: @1808357b0 case 10 / 0x13 builds the tool from the diameter, the shaft
@180435e40, the flute and this contour, so our outline test is not needed). st_verify_cyl / _cyl_x and the same cylinder in the
Front / Right stock planes: 8 port moves, 0 ours (were 8 ours), DLL = port.

**6. The two stockplanes binaries.** gp_newop_seq.gpseq.mcx-9 / mgs_arrowtop_x9.mgs_atx.mcx-9 in the shared golden dir were the
Dec 3 / 4 copies; master's 4916fc76 (Facing saved with its toolpath; the Contour's tool and stock top) re-blessed their text and
put the binaries in a scratch GOLDEN_EXT. This branch cannot change them (the saver writes no true_len; the text goldens are equal):
re-blessed in ~/mastercam-re/regress/golden/stockplanes (+7 KB / +0.6 KB, as 4916fc76 describes).

**Goldens** (blessed, per scene): op 93 scenes, the TOOL lines' true_len only (word diff: 152 true_len words, nothing else); stockplanes mg2_project, mgs_active_project, mgs_arrowtop, mgs_delete, mgs_delkey, st_cyl_facing,
st_facing_stock: the project's TOOL line true_len=0 -> 72 only (FLAT END MILL - 10 from the library, FUN_1807dd800); st_verify_cyl_x:
the cut through the port (the colour line counts nails, 4071 of 15842, instead of cells); misc verify_planes: 18648 -> 18644 cells
(the Front-plane op is our engine's, whose outline now has the library tool's true length).

**Oracles** (d6c629fc+): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 31/32 (helix_c), stock 9/9, bull 41/41, cdrill 19/20 (deep_c), tap 20/22 (deep_c, rt2_c), compare
6/15 (9 known, above). postreg 0/16. Suites (NOBUILD=1): verify_test, lathe_verify_test, opdrag, stockmodel_ui_test, horiz_test,
pencil_test, save_reopen_test rc 0; misc 1/217, stockplanes 8/211 (all blessed above); op 98/1208: area_tool_recalc x2 (baseline) and 93 scenes / 96 projects whose
only change is true_len=0 -> the library tool's OverallLength (72, 79, 89, 41, 100, 125, 133: FUN_1807dd800), blessed.

**Per-part table** (app d6c629fc, vtrace; replay DLL vs port): all 0 ours, rc / nails 0 diffs.

| part | port | ours | DLL volume = port | rc diffs | nails |
|---|---|---|---|---|---|
| BRACKET4 | 23081 | 0 | 10123.1074 | 0 | 0 |
| buckle-v12 | 17145 | 0 | 5201.23438 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 0 | 26998.0996 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 0 | 446271.344 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 0 | 324959.469 | 0 | 0 |
| tramming-rod | 7821 | 0 | 41300.1211 | 0 | 0 |
| st_verify_cyl (library FLAT END MILL - 10, Stock Setup cylinder, Top) (new: was 8 ours) | 8 | 0 | -7.38759475e+11 | 0 | 0 |
| the same cylinder in the Front stock plane (new) | 8 | 0 | -7.38759475e+11 | 0 | 0 |
| the same cylinder in the Right stock plane (new) | 8 | 0 | -7.38759475e+11 | 0 | 0 |
| st_verify_cyl_x (axis X) (new: was ours) | 8 | 0 | -5.86748969e+10 | 0 | 0 |
| BRACKET4, Stock Setup solid (st_verify_solid, MW-SOLID OCCT mesh) | 11171 | 0 | -8.23191536e+11 | 0 | 0 |
| mill.mcam_8 | 404 | 0 | 11.3253317 | 0 | 0 |
| router.mcam_8 | 536 | 0 | 9.112813 | 0 | 0 |
| TUTORIAL 2 SWARF_METRIC | 120130 | 0 | 516210.156 | 0 | 0 |
| TUTORIAL 2 SWARF | 71021 | 0 | 31.4347019 | 0 | 0 |
| CURVE 5 AXIS REVIEW | 29166 | 0 | 107.90712 | 0 | 0 |
| RASTER | 355873 | 0 | 78.6522522 | 0 | 0 |
| BLOCK | 399 | 0 | 6.01452732 | 0 | 0 |
| CONTROL HORN | 75 | 0 | 22.5378323 | 0 | 0 |
| RESTMATERIAL | 5315 | 0 | 12.8424168 | 0 | 0 |

(The tramming-rod Options / Stock Setup cylinder rows of 10.bb were not re-run: nothing on their path changed.) Still ours: MULTIAXIS
ROUGHING FALSE FLOOR (tilted moves).

**Next:** Compare's residual (decode the Pulldown pass @180475b70 -> @1804687a0 and the kd-tree pruning @180891280 / @18088be10;
then the type-16 mesh builders' wall / bottom vertex colours @1802d2e60 / @1802d3950 / @1802d5dd0 against `RENDER` with DRAWMODE
13; the Workpiece target from MW-SOLID's OCCT mesh); 4/5-axis (FALSE FLOOR, scratch mw31 a5/t13); helix_c (the checked shaft's order
on a full turn); the tap's corner; the plunge / level id tie; the general factory's cones / steps; 10.ak's rest (lathe stock, machine
simulation, stock save / load, remaining Verify options).

### 10.bd Compare: what the comparer really measures against (the Pulldown output, the leaf cache); the Workpiece target from MW-SOLID (mw-engine-37, 2026-12-21; from mw-engine-36 14bec303, master merged at ba11ccaf)

**1. Compare's residual, decomposed (decoded; NOT yet ported - the port and mw_compare_oracle are unchanged: 6 / 15 identical, 9 known).**
Dumps: scratch mw37 p1.c (@180475b70, @1804687a0, @1803c2610, the kd-tree walk @180891280, @18088be10, @1808920f0), p2.c (the
Pulldown's stages), p3.c (DistCalcMesh @1807938d0 -> @1808880d0, @1808899c0, the tree build @18088dad0), p4.c (the consistency fixer
@18063beb0). New oracle probes (cf6a7e18): `TARGET0 file` = SetTarget with bTryToCloseBorders 0 (no Pulldown; a harness probe, not
Mastercam's path); `PULLDUMP` prints the Pulldown settings and sets settings byte +0x9da, so mwvPullDownMeshCreator writes its stage
meshes (binary STL, @180478590 -> @18062ae40) to c:\temp\, which peloader maps to `PELOADER_TEMP` (win32.c host_path).
- The comparer thread @1803c2610: with +0x48 (bTryToCloseBorders, true from Mastercam) each target mesh is REPLACED by the Pulldown
  output (@180475b70 returns a new mwTMesh; it is what goes into the comparer's +0x50 list and into both the closest-point structure
  @1803be0a0 and the ray tester @1803bf0f0). Settings read by @18047ab80 (oracle PULLDUMP, defaults): +0x9e4 = 0.015 (float; the
  "vertical" normal-z band, FUN_18046dbc0 param_2 -> @180472f50 / @180470d60), +0x9de = 1 (-> +0x182, @180472f50 param_3), +0x9e0 = 0
  (-> +0x183, @180477d10 param_7: @180472770 not run), +0x9da = 0 (stage dumps), +0x9dc = 0 (-> +0x181: the hidden-triangle search
  @1805adaa0 not run).
- Pipeline (@1804687a0): @180476ff0 = @18063beb0 (the consistency fixer: vertices welded through a map @180636360, faces added
  @1806379b0, orientation made consistent @180638670 - it REORDERS the triangles and ROTATES / flips their vertex order), @1800a6f60
  (import into an OpenMesh PolyMesh), @18046dbc0: the minimum Z of the points (@180476b10), regions (@180472f50), three
  RegionNormalDirectionFilter passes (1, 2, 3) each into its own mesh (@18046cfb0), the region boundaries reoriented and pulled down
  to the minimum Z as "curtains" (@180477d10 -> @18046d450 per boundary loop; log "Eliminated 0 close parallel curtains from N
  curtains"), the empty-result fallback @18046fe20, then @1802ea9a0 concatenates the meshes of the list (points in list order) into
  the output mwTMesh. Example (scratch mw37 pd/dump_wedge): the 12-triangle wedge comes out as 20 triangles - the 12 reordered (the
  up-facing top first, the others with their winding reversed) + 8 curtain triangles (the 4 top-region border edges down to Z 0,
  2 triangles each). The sphere (576) and cone (160): output 576 / 160 triangles.
- The closest-point structure: DistCalcMesh (@1808880d0): points welded by exact float position (a map, lexicographic x, y, z),
  triangles with an edge <= 1e-6 or area <= 1e-6 dropped (@1808899c0), the per-triangle record @18088abc0, then the tree @18088dad0
  (maxHandles = max(100, triangles >> 11), maxDepth 16 from @1803be0a0; split choice over the 3 axes with straddle counts, leaf boxes
  with axes (1,0,0) (0,1,0) (0,0,1) and half sizes: @18088be10's point-box distance). NOT ported (1150 decompiled lines).
- The leaf loop of @180891280 (DECODED): per thread, per leaf slot a 9-float cache {P, unit (X - P) / d (0 when d <= 1e-6), d2, d,
  done}; a cached triangle is evaluated again only when d2_old <= |P - P_old|^2 or (d_old - (P - P_old) . u_old)^2 <= best; the
  closest point found replaces best when strictly smaller; d2 0 ends the walk. The face vector it returns (@18088b7a0 param_4) is
  (v2 - v1) x (v0 - v1) of the winning triangle (only used at d = 0).
- Evidence (scratch mw37 cmp1.sh, pd/): (a) DLL TARGET0 vs the port: wedge / sphere / rot identical, cone / cyl 1 nail each;
  (b) the port given the DLL's own Pulldown output (PullDownMesh_5_Complete_Mw_Mesh.stl -> ASCII) as its target: rot / sphere / cone
  identical, wedge 1, cyl 3; (c) the same + the leaf cache over ALL triangles in mesh order (scratch leafcache_experiment.patch,
  MWX_LEAF=1): wedge, rot, cyl, sphere, cone and odd ALL identical; the cache off (MWX_NOCACHE=1): wedge 1, cyl 3 again. So every
  remaining Compare nail difference is (1) the Pulldown output mesh and (2) the kd-tree leaves' cache; the flat scan is O(triangles)
  per nail and not usable on part meshes, so the tree build @18088dad0 must be ported with the cache.
- Next for Compare: port @18063beb0 (with @180638670), the OpenMesh import, @18046dbc0's regions / filters / curtains and @1802ea9a0
  exactly (compare stage by stage with PULLDUMP's files: _1_After_Consistency_Fixer, _2_Imported_To_OpenMesh,
  _2_Visible_Triangles, _3_Result_Curtains, _5_Complete_Mw_Mesh); then DistCalcMesh + the tree @18088dad0 + the leaf loop with the
  cache (patch above); then the type-16 display mesh colours (10.bc 3 (b)).

**2. The Workpiece target (answer (a): the MW-SOLID OCCT mesh, done).** The workpiece Mastercam sends (vf_wp_build: SIM-WP1) meshes
each solid through FUN_180831560 -> wr_stl(tol = the workpiece tolerance) -> sld_to_stl -> Parasolid PK_TOPOL_render_facet
(simulator.md SIM-MESH1); it is the Compare target "Workpiece" (vf_cmp_workpiece_tris). Now a solid with an XT is OCCT's BRepMesh at
that tolerance with mcgeomsld's Parasolid options (occt_mesh_xt_stock, as MW-SOLID's stock): the APPROVED APPROXIMATION (marked in
cui_verify.c); the display's facets only when OCCT cannot mesh it. `vfwpdump` prints the OCCT-meshed count. The fixtures (the same
mesher FUN_180831560) still use the display's facets (question below).

**3. Not started this session:** 4/5-axis (MULTIAXIS ROUGHING FALSE FLOOR: 7317 tilted moves ours, scratch mw31 a5/t13), helix_c, the
tap's corner radius, the plunge / level id tie, the general factory's cones / steps, 10.ak's rest.

**Goldens** (blessed, per scene): misc sim_workpiece, sim_workpiece_fix - BRACKET4's workpiece 1712 display facets -> 904 OCCT
triangles at the workpiece tolerance 0.05 (same box; translucent workpiece count likewise), and the vfwpdump line names the
OCCT-meshed solids (item 2).

**Oracles** (03173b97): field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 31/32 (helix_c), stock 9/9, bull 41/41, cdrill 19/20 (deep_c), tap 20/22 (deep_c, rt2_c), compare
6/15 (9 known: item 1). postreg 0/16. Suites (NOBUILD=1): verify_test, lathe_verify_test, opdrag, stockmodel_ui_test, horiz_test,
pencil_test, save_reopen_test rc 0; stockplanes 0/211; misc 2/217 (the two workpiece scenes, blessed); op: area_tool_recalc x2
(baseline).

**Per-part table** (app 03173b97, vtrace; replay DLL vs port): unchanged from 10.bc - all 0 ours, rc / nails 0 diffs.

| part | port | ours | DLL volume = port | rc diffs | nails |
|---|---|---|---|---|---|
| BRACKET4 | 23081 | 0 | 10123.1074 | 0 | 0 |
| buckle-v12 | 17145 | 0 | 5201.23438 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 0 | 26998.0996 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 0 | 446271.344 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 0 | 324959.469 | 0 | 0 |
| tramming-rod | 7821 | 0 | 41300.1211 | 0 | 0 |

(The training-part, sample and Stock Setup rows of 10.bc were not re-run: nothing on their cut path changed - only the oracle's
probes and the workpiece mesh did.) Still ours: MULTIAXIS ROUGHING FALSE FLOOR (tilted moves).

**Next:** item 1's port (Pulldown stage by stage, then DistCalcMesh's tree + leaf cache, then the type-16 wall colours); then
4/5-axis; helix_c; the tap's corner; the plunge / level id tie; the general factory's cones / steps; 10.ak's rest (lathe stock,
machine simulation, stock save / load, remaining Verify options).

### 10.be The Pulldown pass, stage 1 ported (the consistency fixer); the region stage decoded (mw-engine-38, 2026-12-21; from mw-engine-37 6c756c93, master merged at 4a03422e)

**1. Stage 1 PORTED, bit-identical: the consistency fixer** (5005e120; viewer/mw_mesh.c `mw_pull_fix`, not yet in the app path).
@180477090 -> @180476ff0 = @18063beb0(mesh, dedupe 1, mode 1, flip-if-negative 0):
- weld (@180636360): each corner's position through a hash map, value = the corner's point index; the FIRST index of a position is
  kept; equality is exact float (the hash @180637840 maps -0 and +0 to 0, so (15, -0, 0) welds to (15, 0, 0) - the cone case);
- faces (@1806379b0): edges ab, bc, ca as (min, max) of the welded indices, numbered as first seen (also for a face dropped later);
  the face stored as its SORTED edge triple; a face whose sorted triple was seen is dropped (dedupe set +0x100); +0xb0 bit = the
  face runs its first (lowest) edge from hi to lo; @18063d7b0 registers the face on each edge: two slots, a third makes the edge
  non-manifold (-2, group index; groups keep every face in registration order);
- @18063b910: per group, a face whose sorted triple repeats is marked done together with the first one (so degenerate faces like the
  sphere's pole triangles (P, Q, P) - registered twice on P-Q - never reach the output: 576 -> 528);
- @180638670: faces in index order, each not-done face starts a component; breadth-first queue; per face the corner loop is
  [edge0.lo, edge0.hi, the third corner from edge2]; for each of its 3 edges with a recorded direction (1 = used lo -> hi, 2 = hi -> lo)
  the loop's pair on that edge is swapped when it runs the edge the recorded way (no break: all three edges), each swap toggling the
  face's flip bit; the triangle (loop) appended; every edge's direction recorded; neighbours pushed per edge (slot 0, slot 1; a
  non-manifold edge not crossed); mode 1 = the signed area sum (float of sqrt(double |(v1 - v0) x (v2 - v0)|^2), minus when flipped);
  a component with a negative sum gets corners 0 and 1 swapped in all its faces. Output points = the input points (welded indices).
- Oracle: NEW tools/tests/mw_pulldown_oracle.sh (PULLDUMP per mesh into its own PELOADER_TEMP; mw_field_cli `PULLFIX in out`):
  15 / 15 identical (cyl, cylodd, cone, wedge, sphere, step, rot + flip, inv, invmost, dup, nm (two boxes on one edge), two
  components (one inside out), open, fin (three faces on an edge)). Needs a peloader with PULLDUMP (cf6a7e18; `PEL=` overrides).

**2. Stages 2-5 DECODED (not ported yet).** Decompiles in scratch mw38 q1.c-q8.c (+ mw37 p1.c / p2.c); filter vtables q3.c / q5.c.
- OpenMesh import (@1800a6f60): corners through a std::map<point, vertex> (lexicographic float <), faces with 3 distinct vertices
  added (add_face); face vertex order kept (the face's halfedge is the last one, so to_vertex starts at v0). The stage-2 dump's
  -0 shows as +0, but the final mesh carries the INPUT bits (checked on the cone), so vertex bits = the welded input points.
- Per-face normals (@18047aad0 -> FUN_1802efd70, not decoded: OpenMesh calc_face_normal), vertex normals (@1807ca3c0, normalised
  sums), minimum Z of the points (@180476b10).
- Regions (@180472f50, RegionDiscriminator): per face a 24-byte record (@180476670): +0 face, +4 / +5 / +6 flags (component visited,
  in a region, seeded), +8 component, +0xc region (-1), +0x10 TYPE from the face normal's z and the band b = +0x9e4 (0.015):
  nz > b -> 1 (up), -b <= nz <= b -> 3 (vertical), nz < -b -> 2 (down); +0x14 the face's highest vertex Z. Components
  (@180474ad0, flood over edge neighbours @18046c2e0): per component the seed = the first face with the strictly highest max Z
  (scan starts at the component's first face). Seeds processed (@180474e60) through @180473e50: a region grows breadth-first from the
  seed with the seed's type; a neighbour (@18046c590, across each halfedge with a face) not yet in a region joins when compatible
  (@18046cd50 with +0x182 = 1: same type; region 1 or 2 takes type 3 faces; a region of type 3 takes any type and BECOMES it),
  otherwise it is queued as a new seed (+6). So a wedge's seed is a wall (max Z 20, index 2), its region absorbs the bottom and
  becomes type 2; the top is its own type-1 region.
- Each region's face list is filled in FACE INDEX order (@18046f3f0); @180471dc0 / @18046d9e0 / @1804760d0 / @180473350 /
  @180473cb0 are bookkeeping (region groups for the curtains; q4.c / q7.c, not fully read).
- Three meshes by RegionNormalDirectionFilter k = 1, 2, 3 (@180472660: region type == k), each face also through FaceVisibleFilter
  (all visible: +0x181 = 0, no hidden-triangle search) and FaceVisibleOrVerticalFilter (@180472560: visible or |nz| <= b); copied
  by @18046ce50 -> @18046fc40: vertices mapped per source vertex (new vertex on first use, std::map by handle), corners v0 v1 v2,
  REVERSED as (v0, v2, v1) when FUN_180478230(region) (type 2 -> 1, type 1 / 3 -> 0).
- Curtains (@180477d10): regions passing RegionResultingNormalDirectionFilter {1} (@180472670: type 1, or type 2 counted as
  2 - reversed = 1); RegionReorientedBoundariesRetriever (@18046be40): per face of the region, per halfedge whose opposite has no face
  or a face of another region -> @18046c1a0 (NOT decoded: the container, its order and the reorientation); @18046ca90 makes the edge
  list (NOT decoded; +0x183 = 0 so @180472770's parallel-curtain elimination is off). Per edge (a, b) (@18046d450): nothing when a, b
  have the same X and Y; else A = copy(a), B = copy(b), Da = (a.x, a.y, minZ) (@180475520); a.z > minZ -> triangle (A, Da, B);
  b.z > minZ -> Db, triangle (B, Da, Db). The wedge: 4 top edges -> 8 triangles in edge order (v7->v6, v6->v5, v4->v7, v5->v4 by
  the OpenMesh vertex numbers: not a walk, not sorted - the container order is the open point).
- Empty result (@18046fe20): all faces into the first mesh. Join (@1802ea9a0): the non-empty meshes in list order (k = 1, 2, 3,
  curtains), points concatenated, faces as to_vertex of h, next(h), next(next(h)); then mwTMesh @1805fef00.
- Evidence (scratch mw38 h1.py): "type 1 faces, then the others reversed (v0, v2, v1), in index order, then the curtain dump" equals
  the final mesh bit for bit for the wedge, rot and sphere; the cone differs only in -0 bits (h1 compared with the stage-2 dump's
  normalised zeros); cyl / cylodd differ only because the walls + bottom form one type-2 region whose faces interleave in index order
  - consistent with the region rule above.

- Boundary edges (decoded late, scratch mw38 q9.c): @18046c1a0 appends the halfedge to a std::list (its OPPOSITE when the region
  is reversed, FUN_180478230), in face order then halfedge order; @18046ca90 turns each list entry h into (to_vertex(opp(h)),
  to_vertex(h)) through FUN_18046bba0 (a container, NOT decoded: likely where the wedge's order and any dedupe of the two regions'
  shared edges come from), then FUN_1804743d0 writes the loop list (NOT decoded). The face normal FUN_1802efd70 =
  FUN_1802efbd0(v0, v1, v2) of the face's corners (NOT decoded).

**3. Not started this session:** the kd-tree @18088dad0 + leaf cache; the type-16 wall colours; fixtures via OCCT (answer: (a) the
same mesher as the workpiece: OCCT at the workpiece tolerance, MW-SOLID, display facets only as fallback); 4/5-axis; helix_c; tap
corner; plunge / level id tie; the general factory's cones / steps; 10.ak's rest.

**Oracles:** mw_pulldown_oracle 15/15 (new). The app path is unchanged (mw_pull_fix is not called), so the other oracles and the
per-part table stand as in 10.bd (not re-run: nothing on the cut / compare path changed). Re-run (048ff204+): every MW oracle as in
10.bd (field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24, rapid 28/28, mesh
50/50, thread 31/32, stock 9/9, bull 41/41, cdrill 19/20, tap 20/22, compare 6/15 (9 known)); postreg 0/16; suites (NOBUILD=1):
verify_test, lathe_verify_test, opdrag, misc, stockmodel_ui_test, horiz_test, pencil_test, save_reopen_test rc 0, stockplanes 0/211,
op: area_tool_recalc x2 (baseline). No golden changed.

**Next (in order):** (1) decompile FUN_18046bba0 / FUN_1804743d0 (the boundary edge container and its order) and FUN_1802efbd0 (face normal);
port stages 2-5 in mw_mesh.c (`mw_pull_mesh`: fixer -> regions -> 3 meshes -> curtains -> join) and extend mw_pulldown_oracle to the
_5_Complete_Mw_Mesh dump (bit for bit), then feed it to mw_target_build (the comparer's target, mw_compare_oracle should then
leave only the kd-tree cases); (2) DistCalcMesh (@1808880d0: weld by exact position, edge / area <= 1e-6 dropped) + the tree
@18088dad0 + the leaf loop's cache (mw37 leafcache_experiment.patch); (3) the type-16 wall colours; then fixtures via OCCT, 4/5-axis,
and the rest of 10.ak / MW-10.

### 10.bf The whole Pulldown pass, DistCalcMesh's kd-tree and leaf cache: Compare's distance identical; fixtures via MW-SOLID (mw-engine-39, 2026-12-21; from mw-engine-38 33ce1bba, master merged at 333862ce)

**1. Pulldown stages 2-5 (86623e90).** `mw_pull_mesh` (mw_mesh.c) after the fixer: the OpenMesh 2.x import (@1800a6f60: vertices
by float position, -0 == +0; add_face @1800adf90 with its complex vertex / edge and relink failures; the failed faces re-added on
duplicated vertices by ImporterT::finish @1800afcf0); face normal @1802efbd0 = (v2 - v1) x (v0 - v1) normalised; face type by nz
with band 0.015 (> b: 1, |nz| <= b: 3, < -b: 2); regions @180474e60 / @180473e50 / @18046c590 / @18046cd50 (BFS from the
highest-max-Z face; a type 1/2 region takes type 3 faces, a type 3 region takes any and becomes it), each region's faces in index
order; the three type meshes (@18046cfb0; type 2 reversed (v0, v2, v1)); the curtains @180477d10: the boundary halfedges of the
type 1/2 regions (the opposite one for a reversed region) into the undirected edge map @18046bba0 keyed (lo, hi) by float
position, an edge kept when only one direction occurs, in the map's sorted order (@1804743d0); per edge (a, b) with differing XY
the triangles (A, Da, B) when minZ < a.z and (B, Da, Db) when minZ < b.z; the empty-result fallback @18046fe20; the join
@1802ea9a0. mw_pulldown_oracle compares stage 1 and the _5_Complete_Mw_Mesh dump: 21/21 bit-identical (new: touch, over, negz,
tilt, bowl, fan).

**2. The target is the Pulldown output (823c0059):** verify.c (Compare, @1803c2610 with bTryToCloseBorders = 1) and mw_field_cli
TARGET / TBOX run mw_pull_mesh before mw_target_build; TARGET0 keeps the raw mesh (oracle probe).

**3. DistCalcMesh + kd-tree + walk (bb4d257b)** replace the grid ring search in `closest()` (the vertical-ray grid @18058a6a0
stays):
- @1808899c0: corners welded by exact position (first-seen numbering); a triangle dropped when two indices are equal, an edge
  length <= 1e-6 or the area 0.5 |cross| <= 1e-6; records @18088abc0. @1803be0a0: maxHandles = max(100, n >> 11), n = the sum
  over the targets of a 0x18-byte-element vector's size (mw37 p1.c l.3229; ours: the Pulldown output's triangle count - NOT
  CONFIRMED which count; it only matters above 204800 triangles), maxDepth 16.
- @18088dad0: per axis the median = nth_element of the 3n corner coordinates at 3n/2; left = a corner < s, right = a corner >= s,
  straddle = both; the axis with the fewest straddlers (strict <); a leaf when depth == 0, n <= maxHandles, or left / n or right /
  n > 0.9 (double); children +0x28 (left) / +0x30 (right), lists in order.
- Leaf box (@1808ade40 -> @1806da130 -> @1806eb580): the corners' mean (sequential float sum, * 1/n), covariance (* 1/n), WM4
  Eigen (@1806ed2f0: Tridiagonal3 @1806ed500, QL @1806ecbd0 32 iterations, IncreasingSort @1806eca10, GuaranteeRotation negates
  column 0), the extents along the eigenvectors, centre = mean + sum of the axis mid terms (@1806cf1c0 order), half sizes.
- @180891280: near child first, the far one only while best > (split - P[axis])^2; a leaf when the box distance (@18088be10) <=
  best; per triangle the cache {P, u, d2, d} (re-evaluated when d2_old <= |P - P_old|^2 or (d_old - (P - P_old) . u)^2 <= best),
  d <= 1e-6 -> 0; d2 < best replaces; 0 ends the search. Warm start from the last closest point + 1e-6 (@1808920f0) as before.
- mw_compare_oracle 15/18 (wedge, cyl exact; new bigsphere (4096 triangles, many leaves), terrain, terrain_fine (open height
  field: curtains)); 3 known: render, render_off, render_lazy (type-16 wall / bottom colours, not decoded). Speed: a 60000-triangle
  target at precision 0.1 (120k columns) Compare in < 4 s in mw_field_cli including its O(n^2) ASCII STL reader.

**4. Fixtures via OCCT (c66ad989):** vf_fix_build meshes a solid with Parasolid data with occt_mesh_xt_stock at the workpiece
tolerance (MW-SOLID, as the workpiece); the display's facets only when OCCT cannot (counted; vffixdump prints the OCCT count).

**Per-part table (tb1, scratch mw39 table.sh, all six parts, 60 ops):**

| part | moves | DLL volume | port volume | nails diff | maxdz | id diff |
|---|---|---|---|---|---|---|
| buckle-v12 | 17145 | 5201.23438 | 5201.23438 | 0 | 0 | 0 |
| BRACKET4 | 23081 | 10123.1074 | 10123.1074 | 0 | 0 | 0 |
| tramming-rod | 7821 | 41300.1211 | 41300.1211 | 0 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 26998.0996 | 26998.0996 | 0 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 446271.344 | 446271.344 | 0 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 324959.469 | 324959.469 | 0 | 0 | 0 |

**Oracles (c66ad989, recorded):** field 7/7, cut 82/82, arbor 58/58, mesh 50/50, cone 66/66, holder 98/98, chamfer 28/28, general
49/49, drill 24/24, rapid 28/28, thread 31/32, stock 9/9, bull 41/41, cdrill 19/20, tap 20/22, compare 15/18 (3 known), pulldown
21/21; postreg 0/16. Suites (NOBUILD=1, scratch XDG): verify_test, lathe_verify_test, opdrag, stockmodel_ui_test, horiz_test,
pencil_test, save_reopen_test rc 0; stockplanes 0/211; op 2/1216 (area_tool_recalc x2, baseline); misc 6/217 before blessing.

**Goldens** (blessed, per scene): misc sim_workpiece_fix (the fixture solid 1712 display facets -> 904 OCCT
triangles); sim_vis3, vfopts_fixtrans, vfopts_fixtures, vfopts_fixverify (the "drawn with the display's facets" note gone: the
fixture solid is OCCT-meshed); vfopts_fixsurf (the vffixdump line names the OCCT count, 0).

**Next (in order):** (1) the type-16 display mesh's wall / bottom colours (render cases of mw_compare_oracle; the slow-type
builders' colouring); (2) 4/5-axis (MULTIAXIS ROUGHING FALSE FLOOR); helix_c; tap corner radius; plunge / level id tie; the general
factory's cones / steps; 10.ak's rest / MW-10.
### 10.bg maxHandles decoded; Compare's display colours (18/18); the plunge / level id tie; 5-axis: what is known (mw-engine-40, 2026-12-21; from mw-engine-39 019714b6, master merged: up to date)

**1. maxHandles (decoded, no app change).** @1803c2610 builds a map {target id (plVar14[4]) -> the Pulldown output's mwTMesh<float> *
(local_240)} and hands it to @1803be0a0; there n = the sum over the map of (mesh +0x18)->(end - begin) / 0x18 after the null check
of +0x10 (an mwAutoPointer {+0x10 data, +0x18 T *}). That vector is the triangle vector (24-byte mwTTriangle): the welding loop
@1808899c0 walks the same +0x10 / +0x18 vector as triangles, corner by corner through FUN_1800a3af0(mesh, triangle, corner). Slot 51
SetTarget takes one mesh, so n = the Pulldown output's triangle count before welding / drops = the port's g->nt (mw_mesh.c kd_build,
comment updated). The "NOT CONFIRMED" of 10.bf is gone.

**2. Compare's display mesh (9f72f853): mw_compare_oracle 18/18 (render, render_off, render_lazy now identical, normals too).**
- @1802d6b20 compares a cell's four vertex colours (+0x18) as 32-bit integers (cmp at @1802d7165 .. @1802d7174; the operands are
  loaded with mov 0x18(%r..),%r12d etc.). Ghidra's float view (10.ac "compared as floats") was wrong: with an alpha-255 mesh colour
  and blue >= 0x80 every colour is a float NaN, and the port sent every cell to the multi-colour list (25151 vs 16716 lines).
- @1802d31e0 (multi-colour triangle) and @1802d77b0 (steep triangle) take, for scheme types 2 and 16 (scheme +8), the colour of
  @1802d1bd0 instead of the reddest / lowest vertex: per vertex its nail's +4 word (FUN_180430b40(field +0x138, ix +0x1c, iy +0x1e),
  0x2c-byte nails); a vertex whose word is 0x7fffffff (in vertex order) gives its colour; else the words read as floats: f < -0.0
  (DAT_180a1cfd0) and f <= the lowest so far (from 3e38, DAT_1809f16b0) -> that vertex's colour (a negative seen), else f > the
  largest so far (from -3e38, DAT_180e5641c) -> that one's (comiss jbe / jb: a NaN takes neither); the negative one wins; neither:
  0xff000000. In @1802d77b0 the "lowest" z stays the first vertex's for these types. Port: mw_mesh.c dev_col / dev_type.
- mw_field_cli prints the oracle's "RENDEROPT now" line and the RENDER line's "lines N" (harness only).

**3. The plunge / level id tie (0fde269d): mw_tap_oracle 22/22, mw_cdrill_oracle 20/20 (deep_c, rt2_c, cdrill deep_c fixed).** The
DLL lowers the plunge-end nails on the level move by 2.4e-7 and keeps the plunge's id (4) with and without the checked shaft. In the
_c cases the checked shaft's pre-stamp (@180269370 -> @18032ddd0, on the plunge, after the flute) stamps the flute's pending end and
clears +0x1e2c; the level move then took the start face with the NEW ids in the port. @1804bc150 (10.am, gdb) sets the writer's ids
(+0x1f0) to the move's before slot 2 only when the move does not continue the last one, so slot 2 of a continuing move draws with the
last move's ids whether or not its end was stamped. Port: MwCone.cont (oneside_linear's !newc) / has_last; di = pending || (cont &&
has_last) ? pend_ids : ids.

**4. 4/5-axis (MULTIAXIS ROUGHING FALSE FLOOR): decode started, nothing ported.**
- The managed side: SimulationStream.SelectEngine(useDexelblock) -> DataModel 3 when (Force5Axis || useDexelblock) unless
  UbvsIniParams.ForceDataModel == 1 (2 forces it). useDexelblock comes from machsim.dll's IMachsimObjectBVListener::SelectEngine
  (listener vtable +0xa0, then +0xa8 SetUpfrontData) called by **mcamConvertors::mwSessionHandler slot 3 @1801960b0** (vtable
  @180ce1788, base CNCSessionHandler @180ce1728; built by @1801943e0 from mwVerifyBackplotListener @180cdf388's @18018efb0, which
  keeps it at +8). @1801960b0's argument: {+0 bool use5axis ("UBVS::SelectEngine use5axis=" log), +1 bool (-> listener +0x128),
  +4 int, +8 int (allowAutoAdjustPrecision = !(+1 || +0xc || +0xd || 2 * DAT_1811a6664 <= +8)), +0xc bool, +0xd bool}.
  NOT FOUND: who calls slot 3 and how use5axis is computed from the job (the machsim project lacks most functions; scans of
  machsim's indirect +0x18 calls in scratch mw40 calls18*.txt did not find it). Next: the callers of mwVerifyBackplotListener slot 0
  (@18018efa0, returns +8) - e.g. Ghidra with the machsim program analysed (not read-only) or gdb is not possible (machsim runs
  only inside Mastercam).
- Oracle `CUTQ x y z w i j k x y z w i j k` (mwv_oracle.c: Cut with the frames' quaternions, w first). Both models cut a tilted
  flat end mill (box 40 x 30 x 20, precision 0.5, D6 at z 15, (5,15) -> (35,15)): DataModel 1 vertical 22888.75, 30 deg about Y
  22639, about X 22654.625; DataModel 3 (initial 23381.0703) 22384.3809 / 22187.4004 / 22211.4785. So the nail field takes tilted
  moves too; which model Mastercam picks for the part depends on use5axis (above). The port has neither tilted path.

**Per-part table (tb1, scratch mw40 table.sh, all six parts, 60 ops; app at 0fde269d):**

| part | moves | DLL volume | port volume | nails diff | maxdz | id diff |
|---|---|---|---|---|---|---|
| buckle-v12 | 17145 | 5201.23438 | 5201.23438 | 0 | 0 | 0 |
| BRACKET4 | 23081 | 10123.1074 | 10123.1074 | 0 | 0 | 0 |
| tramming-rod | 7821 | 41300.1211 | 41300.1211 | 0 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 26998.0996 | 26998.0996 | 0 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 446271.344 | 446271.344 | 0 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 324959.469 | 324959.469 | 0 | 0 | 0 |

(No ours moves on any of them; MULTIAXIS ROUGHING FALSE FLOOR stays 7317 tilted = ours, item 4.)

**Oracles (0fde269d):** field 7/7, cut 82/82, arbor 58/58, mesh 50/50, cone 66/66, holder 98/98, chamfer 28/28, general 49/49,
drill 24/24, rapid 28/28, thread 31/32 (helix_c), stock 9/9, bull 41/41, cdrill 20/20, tap 22/22, compare 18/18, pulldown 21/21;
postreg 0/16.
Suites (NOBUILD=1, scratch XDG): verify_test, lathe_verify_test, opdrag, stockmodel_ui_test, horiz_test, pencil_test,
save_reopen_test rc 0; misc 0/217; stockplanes 0/211; op 2/1216 (area_tool_recalc x2, baseline). No goldens changed (the type-16
fix changes only Compare's display mesh: fewer, shared vertices; no golden records it).

**Next (in order):** (1) use5axis's source in machsim (the callers of mwVerifyBackplotListener slot 0 @18018efa0 / of
mwSessionHandler slot 3; best: a non-read-only analysed copy of the machsim program so references exist), then the tilted path of
the model Mastercam picks for FALSE FLOOR (DataModel 1: tilted sweeps into the nail field; DataModel 3: mwvExtFieldWorkpiece, 7 in
the plan table, 1500+ functions) against CUTQ; (2) helix_c (the checked shaft on a full-turn helix: gdb on @1802520e0 /
@1802504d0, 10.av); (3) the general factory's cones / steps; (4) 10.ak's rest / MW-10 (lathe stock, machine simulation, stock save /
load, remaining Verify options).

### 10.bh helix_c fixed (an arc never drills); the tap's corner radius ported; the cone's ramp caps gated (mw-engine-41, 2026-12-21; from mw-engine-40 70836885, master merged at 41e2a1db)

**Parked (user decision ENG-MX, "no on multi axis and surface for now"):** the 4/5-axis item (use5axis / DataModel 3, MULTIAXIS
ROUGHING FALSE FLOOR's 7317 tilted moves) is not worked on. What 10.bg found stays; the oracle command `CUTQ` (mwv_oracle.c) is kept.

**1. helix_c (43046413): mw_thread_oracle 34/34.** gdb on the case (break @180250580 = ToolTraceUtil::IsDrillingAlongOrientation,
@1802505a5 its return): the dispatcher (vtable @180a4a718, result byte +8 set to 0 at @180250590) is passed to the trace's slot 5
(+0x28). The linear trace (mwvGeneralLinearToolTrace, vtable @180a01478, slot 5 @18018aae0) reaches the dispatcher's slot 5
@1802520e0 -> @180252170 -> @1802504d0 (the start / end test the port has); the arc's mwvSweepHelixToolTrace (vtable @180a015d8,
slot 5 @1806d1440: jmp visitor+8) reaches the dispatcher's slot 1 = @1803d7040, an empty `ret`: the result stays 0. So an arc never
drills along the axis and @18007f120 always reverses its elements (the shaft before the flute): the full-turn helix whose ends share x /
y collides like the DLL (result 2). (10.av's "@1802520e0 makes a linear trace of the helix" was wrong: @1802520e0 is the linear trace's
slot; on helix_c it is hit only for the four CUTs.) The per-chord @1802504d0 calls (79, from @1800ffbc6) are the pre-stamp's, which the
port already does per chord. Port: mw_cut.c tool_move (asc = ctr ? 0 : tool_drills). New cases helixend / _c (an end mill, two full
turns down).

**2. The tap's corner radius (b31d3e0f): mw_tap_oracle 32/32 (cr1, cr3, cr6, crodd, crrt2 + _c new).**
- The contour: the profile contour extractor's tap slot (mwToolProfileContourExtractor slot 19 @1807e62d0 -> @1807e3d30, the tool
  cloned) -> mwRevolvedToolApproximationCreator<double> slot 19 @1807e5e00 -> mwTapRHApproximation<double> (@180813610 -> @180813680;
  its offset +0x18 is the creator's 0). R = slot 0x48 (diameter) / 2; rc = corner (+0x88) - 0, clamped at 0; a = (90 - tip (+0x98) /
  2) x pi / 180 (DAT_180e60af8). rc > 1e-12: the arc @1802b9630 (center (0, corner), radius rc, start 270, sweep 90 - tip / 2, not
  reversed), the tangent point T = (sin(a) rc, (1 - cos(a)) rc + 0); else T = (0, 0) (and a line of no length). Then the lines T ->
  (R, tan(a) (R - T.x) + T.y) and -> (R, slot 0x20 = the flute). sin / cos / tan are cadcam's own (@1806cea50 / @1806ce900 /
  @1806cecc0: Cody-Waite reduction + polynomials; ported bit for bit as mw_sin / mw_cos / mw_tan, the degree versions @1806ce7c0 /
  @1806ce870 with exact zeros at +-90 / 270 and +-180 / 360). The no-corner tap goes through the same code now (same floats as before).
- The general factory @18033be90 hands the contour to mwvToolPartContourToSISweepers' SweeperCreator (vtable @180a9d848, built by
  @18054b7a0; tolerance = (double)PRECISION (+0x94) x settings +0x2e0; +0x2e0 = 0.1 from the settings constructor @1800d7980, the
  global @180eb2df0): slot 0 (an arc) @18054bf80 polygonizes it (@180611150 -> mw2dGeometryPolygonizer<double> (vtable @180abc210)
  slot 4 @180610690: the start point (arc slot 3 @1802bcb20), m - 1 points at start + i x sweep / m (cosd / sind x r + center), the
  end point (slot 4 @1802bc3d0); m = @1806861a0 = max(1, |ceil(pi / 180 x |sweep| / @1806862d0(tol, r))|), @1806862d0 = 2 acos(1 -
  clamp(tol / r, 0, 1)) (1e-12 when smaller); points within 1e-24 squared of the last dropped) and walks the chords (slot 1), the lines
  go to slot 5 = the walker @18054bf90 (gdb: arc (0, 3) r 3, 270 + 31, tol 0.037000000476837158 for PRECISION 0.37; the DLL's log
  "Polygonized geometry has 2 lines", the four sweepers' values equal the port's).
- The walker @18054bf90 is now one function, mw_cut.c mw_tool_walk (zb = (float)min y, h = (float)max y - zb, rb / rt = (float) of x
  clamped at 0; tiny @1805c4590 / cylinder @1805c4460 (now ported: mw_sw_cyl) / disk @1805c43c0 / cone @180539470 {max r, zb, h, the
  lower end's r, the upper's}; bottom exposed for the first sweeper or a line starting off the last end (> 1e-24 squared), which then
  also exposes the last one's top). The tap's flute uses it (verify.c mw_tool_make, mw_field_cli); MW_MAXSW 2 -> 64.
- **The cone sweeper's ramp caps were drawn unconditionally:** @18053eda0 draws the lower cap (@1805c7c60, rb) only when +0x18 is set
  and the upper one (@1805c7d00, rt) only when +0x19 is; the cone sweeper's slots 5 / 6 (@180549ec0 / @18054a080) set +0x18 / +0x19
  (and its disks' +0x1549 / +0x1961) = the walker's exposure. Port: mw_cone.c ramp_sweep gated by bexp / texp. (Before, a joined
  cone's bottom cap wrote nails 2e-6 below the DLL's on a ramp; the sharp tap and the chamfer were not affected.)
- The arc key's OffsetProfileAlongX (10.aj) adds the offset to the walker's doubles (MwCone.xb / xt), not to the float radii (cr3's
  arc: one nail's normal).
- verify.c: the corner no longer refuses (mw_cr = the corner for radius type 1 above 1e-6), the trace's TOOLTAP carries it (corner,
  type 1); a contour of more than MW_MAXSW chords refuses ("tool").

**3. The general factory's cones / steps: looked at, not ported.** It is the collision-checked shrink (sib_make returns NULL, the
move is ours) of a general element whose profile is not one cylinder: @1804c3e90 polygonizes the element's continuous pieces
(@1804c4510, @180611150 with the same tolerance), closes them (@1804c2da0), clamps the offset (min(0.99f h / 2, 0.99f r) of the
polygon's box) and offsets with mw2dPolygonOffseter @1807a19a0 -> @1807a1a80 (a general polygon offset library: @180652b90,
@1807a0380, @1807a16d0, ...; dump in scratch mw41 off.c, 3165 lines at depth 3). **User-facing:** every tap's (and general chamfer
mill's) rapid moves: rapid_el's collision part takes the flute with the rapid tolerance (cone + cylinder) -> NULL -> the rapid stays
ours. None of the six table parts has a tap or a general chamfer in rapid. The DLL's log for a tap's rapid (TOOLTAP 8 40 15 0 0 118,
PRECISION 0.5, SETF 99 0.006; scratch mw41 tr.case): the collision part's element "offset -5.9999998e-005" with "cone (botR=0,
topR=3.9999399, distToTip=6.9998001e-005, height=2.4034064)" and "cylinder (r=3.9999399, distToTip=2.4034765, height=12.596463)": a
mitred inward offset as of the profile mirrored about the axis (the tip rises by d / sin(59 deg), the axis side is not offset), the
top lowered by d. Next step: the offsetter's output for the tap's flute
polygon (gdb on @1807a19a0's out polyline, like the arc above), then decode only the vertex arithmetic it uses for convex line
polygons (mitred inward offsets) - or the whole offsetter if it does more.

**Per-part table (tb1, scratch mw41 table.sh, app at b31d3e0f; all six parts, every op):**

| part | moves | DLL volume | port volume | nails diff | maxdz | id diff |
|---|---|---|---|---|---|---|
| buckle-v12 | 17145 | 5201.23438 | 5201.23438 | 0 | 0 | 0 |
| BRACKET4 | 23081 | 10123.1074 | 10123.1074 | 0 | 0 | 0 |
| tramming-rod | 7821 | 41300.1211 | 41300.1211 | 0 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 26998.0996 | 26998.0996 | 0 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 446271.344 | 446271.344 | 0 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 324959.469 | 324959.469 | 0 | 0 | 0 |

(No ours moves on any of them.)

**Oracles (b31d3e0f):** field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 34/34, stock 9/9, bull 41/41, cdrill 20/20, tap 32/32, compare 18/18, pulldown 21/21. postreg 0/16.
Suites (NOBUILD=1 after the full tree build, scratch XDG copies): verify_test, lathe_verify_test, opdrag, stockmodel_ui_test, horiz_test,
pencil_test, save_reopen_test rc 0; misc 0/217; stockplanes 0/211; op 2/1219 (area_tool_recalc x2, baseline). No goldens changed (no
scene uses a tap with a corner, and the ramp-cap gate changes only joined cones: the corner's).

**Next (in order):** (1) the general factory's cones / steps (item 3 above: the polygon offsetter's vertices for the tap's flute; this
makes every tap's rapid go through the port); (2) 10.ak's rest / MW-10 for 3-axis and lathe, by what user parts exercise: lathe stock,
machine simulation, stock save / load (Mastercam's stock file formats), remaining Verify options. 4/5-axis stays parked (ENG-MX).

### 10.bi The general factory's shrink ported for the walker's contours (every tap's rapid); the stock's tolerance (mw-engine-42, 2026-12-22; from mw-engine-41 73ebad0f, master merged: up to date)

**Parked (ENG-MX):** 4/5-axis, as 10.bh.

**1. The general factory's shrink (@18033be90 -> @1804c3e90 -> mw2dPolygonOffseter @1807a19a0 -> @1807a1a80), ported as
mw_cut.c mw_gen_offset for a contour whose inward offset only trims consecutive lines.** Decoded with gdb on the oracle (scratch mw42:
off2.gdb / off3.gdb dump the polyline, the spliced contours and the walker's lines with a gdb-python list walker; trace3..6.gdb single-step
a call and report the instruction that produced a given double; ll.gdb dumps the line-line intersector's operands):
- @1804c2da0 closes the polygonized contour to the axis: (0, first y) before a first point with |x| > 1e-12, (0, last y) after a last one.
- @1804c3e90 clamps a negative offset to min(0.99f x the box's height / 2, 0.99f x its largest x) (as the one-cylinder shrink, 10.bh).
- @1807a2a50 with the offseter's +0x10 = (offset >= 0) = 0 reverses the polyline (slot 0x38); @1807a2630 makes one line per segment and
  @1807a24c0 moves it by -d along the left normal (-(e.y - s.y), e.x - s.x) / |.| (gdb: (0, 15) (4, 15) (4, 2.403) (0, 0) -> y 15 - d,
  x 4 - d). @1807a0a20 adds a corner arc where 360 - angle < 179.999999999999 and 1e-12 < (360 - angle) pi / 180 d (@180683460: angle =
  -(180 / pi) atan2(cross, dot), + 360 below 0): a convex contour offset inwards turns right only, no arcs (an arc: not ported, -1).
- The arrangement (@1808812f0 / @180880c40 .. @18079fc10) splits the lines where they cross: the parameter on P1 -> P2 is @18069d260
  (@18069cb10's a / b / c: t = ((b + a) + c) / (2 a), clamped to the projections @18069e5d0 of P3 / P4 within [0, 1]) and the point
  GetPointFromParameter @18067dbd0 ((1 - t) s + t e; the ends exact at 0 / 1). Each line's piece between its neighbours' crossings is
  kept, back in the contour's direction (gdb: the two copies of a corner differ by an ulp, each from its own line). Ported only when each
  line meets just its neighbours inside both (a guard: else -1); @1806525d0 / @18061acf0's short / near-collinear point removal: guarded.
- @1804c3360 splits the result by the axis line (0, box y min) -> (0, box y max) (mw2dContourSplit -> @180878d40 -> @180878ba0: lines as
  @1806f8e50 makes them, origin (s + e) 0.5, direction normalized by @1806eb2f0 above 1e-8, half length; crossing t d + o when |det| >
  1e-8 and |t|, |u| within the half lengths; parallel: overlapping when the normalized origin difference lies along within 1e-8). The
  x >= 0 part is kept (the tip's line from (-3.1e-05, 5.1e-05) starts at (-2.2e-16, 7.0e-05), exactly the DLL's).
- @1806fe4f0: y-monotone pieces (@1806fefc0), rising ones (@1806fe910: start y - 1e-12 <= end y), sorted by start y (@1806fef60); the
  lowest is taken and the rest cut at its end y keeping the parts above (@1806fdeb0 / @1806feaa0 / @1806ff240's line (box x min - 1, y) ->
  (box x max + 1, y)): a piece at or below the cut or along it goes (the flute's top line back to the axis, also 3e-15 above the cut), a
  piece crossing it starts at the crossing (1e-16 below: cut), one whose crossing falls outside its half length stays whole (1.3e-15
  below on a corner tap). Overlapping pieces (@1806ff040): not ported.
- The pieces go to the walker again (mw_cut.c walk_into; mw_tool_walk keeps its segments on the element, MwCyl.wseg). sib_make uses it
  for every walker-made element (the tap's flute); the one-cylinder shrink (gen_cyl_shrink) stays for the others.

**2. The stock's tolerance (GETF 110): the rapid block's +0x10 and eps.** SetStockCube's "tolerance=" is set by @18011a3f0: the largest
of 0 and the stock box's sides x 1e-6f (kept when above the old value, 1e-6f before a stock). The port had 6e-05 fixed (right for the
60-wide cubes of mw_rapid_oracle only): a 41.3-wide cube's rapid collision part is "offset -4.1299998e-005". mw_tool_init now takes it
from the field's box (MwField lx / ly / lz; a mesh stock's box from its triangles: the mesh path's tolerance not checked separately).

**Oracles:** mw_tap_oracle 52 of 54, 2 KNOWN (rapbig / _c): 11 new rapid cases (rap, rap90, rap180, rap60, rap135, rapcr1, rapcr3, rapcr6,
rapodd, raptol, rapbig, each also _c). rapbig KNOWN: **a long rapid at PRECISION 1.3 differs from the DLL also for an end mill**
(scratch mw42 b6.case: TOOLS END 20, CUBE 0 0 -40 60 90 0, RAPID 1, CUT 20 40 -25 50 60 -20: VOLUME and 368 nails; the feed of the same
move is identical, a shorter rapid too, and the old fixed tolerances differ the same way) - a rapid item not decoded yet, not the shrink.

**Per-part table (tb1, scratch mw42 table.sh, app at 9d754282; all six parts, every op):**

| part | moves | DLL volume | port volume | nails diff | maxdz | id diff |
|---|---|---|---|---|---|---|
| buckle-v12 | 17145 | 5201.23438 | 5201.23438 | 0 | 0 | 0 |
| BRACKET4 | 23081 | 10123.1074 | 10123.1074 | 0 | 0 | 0 |
| tramming-rod | 7821 | 41300.1211 | 41300.1211 | 0 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 26998.0996 | 26998.0996 | 0 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 446271.344 | 446271.344 | 0 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 324959.469 | 324959.469 | 0 | 0 | 0 |

(No ours moves; none of the six has a tap, so the shrink is exercised by the oracle only.)

**Other oracles (9d754282):** field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 49/49, chamfer 28/28, drill 24/24,
rapid 28/28, mesh 50/50, thread 34/34, stock 9/9, bull 41/41, cdrill 20/20, compare 18/18, pulldown 21/21. postreg 0/16.

**Next (in order):** (1) the long-rapid difference (b6.case, an end mill: decode which rapid part differs, gdb on the collision part's
records); (2) the general chamfer mill's shrink (its contour in doubles - verify.c builds its sweepers from floats - then mw_gen_offset
applies; the chamfer's rapids stay ours until then); (3) 10.ak's rest / MW-10 for 3-axis and lathe (lathe stock, machine simulation,
stock save / load, remaining Verify options), by what user parts exercise. Decode tools in scratch mw42: gq.sh (oracle under gdb),
gqr.sh (unfiltered), off2.gdb / off3.gdb / off4.gdb (contour dumps), trace3..6.gdb (value producers by single-stepping), wt2.gdb
(a watchpoint), cmp1.sh CASE (DLL vs port), go.c (mw_gen_offset on a tap), table.sh / vtrace.sh / replay.sh, allor.sh.

### 10.bj The engine's tolerances from the stock box (the long rapid); the general chamfer mill's contour and its rapids; lathe / stock files looked at (mw-engine-43, 2026-12-22; from mw-engine-42 c1729107, master 02fc8d7e merged: up to date)

**Parked (ENG-MX):** 4/5-axis, as 10.bh.

**1. The long-rapid difference (b6.case) decoded: the split length L is not the CollisionTolerance.** gdb on the oracle (scratch mw43
d1..d9.gdb): the DLL cuts the same three parts as the port (the split's cut part @18007fed0, the collision part @18007f480, the
flute's feed: done stays 0, the record's result 3); the port's extra depth came from the snap (@180329060): with L = 0.006 the cut
part's end lies within the snap tolerance (90 x 1e-5) of its start in z and was snapped, so the collision part ran from a lowered
start. The DLL's cut part is 0.009 long. The block @1800f5550 fills (copied by @1800690e2.. into @1800809d0's context and passed to
@1802b6ba0 as param_5; settings block @1800dbda0):
- +0 .. +0xc, the elements' collision tolerances: @1800f5920 / @1800f5da0 / @1800f56e0 / @1800f5a20 = settings +0x308 / +0x310 /
  +0x318 / +0x320 when not 3e38, else the verifier's +0xb4 / +0xb8 / +0xbc / +0xc0, else @1800f57e0 (settings +0x300, else the
  verifier's +0xb0, else the largest of 1 and the stock box's sides x 1e-4f). SetCollisionTolerance (slot 99: mwCutSimDecorator
  @18001c920 -> mwvEngine @18005cbc0) sets +0xb0 .. +0xc0.
- +0x10 = @1800f5cd0 (+0xc4, else the largest of 1 and the sides x 1e-6f: the stock tolerance of 10.bi); the split's eps (context
  +0x2c) = @1800f5ec0, the same 1e-6.
- +0x14 = L = @1800f5c10: settings +0x330, else the verifier's +0xc8, else the larger of @1800f57e0 and the sides x 1e-4f (gdb: 0.009
  for a 90 wide cube with SETF 99 0.006, 0.003 or none; 0.02 after SETF 99 0.02).
- +0x18 = @18011ae80(workpiece, 1e-5) = @18039be90 of the box: its largest absolute coordinate x 1e-5f (gdb: 0.0016 for x 100 ..
  160; 1 without a stock).
So the engine's default tolerances are box-relative (0.006 only for the 60 wide cubes of the old cases). Port: mw_cut.c mw_tool_init
(MwTool.rbox = the sides x 1e-4, etol / rlen / rtol / reps / rmin from the field's box), mw_tool_set_tol (slot 99: rlen = the larger
of rbox and the value); mw_field_cli: no SETF 99 = the engine's default (was 0.006); verify.c: VF.mw_ctol 0 keeps the defaults.
Mesh stocks (the box from the triangles): checked by gdb (cylodd: L 0.00233789161 = 23.38 x 1e-4, +0x18 0.000187894562).
New cases: mw_rapid_oracle long, longoff (an offset cube), longchk, small, longlo (SETF 99 0.003), tiny (a box under 1: the floor),
each also _d; mw_tap_oracle rapbig / _c no longer KNOWN; mw_stock_oracle cylrap, steprap (rapids on mesh stocks).

**2. The general chamfer mill's rapids through the port.**
- Its flute contour is mwChamferMillApproximation<double> (vtable @180af3848, slot 5 @1808035f0): r = tip / 2, R = dia / 2, the
  points (0, 0), (r, 0), (R, tan((90 - angle) pi / 180) (R - r)) with cadcam's tan (@1806cecc0), up to (R, flute) (@1807ff100);
  a corner above 1e-12 moves (r, 0) by tan(a / 2) x corner and adds an arc (not ported: -1). gdb on the walker's input: (0, 0) (0.5,
  0) (5, 7.7942286340599454) (5, 12) for tip 1, angle 30, dia 10 (machsim's (R - r) / tan(angle) is 3 ulps off). Port:
  mw_cut.c mw_cham_segs; verify.c (VF_MW_CHAMF on the general path) and mw_field_cli walk it with mw_tool_walk (same sweepers as
  before; the contour is kept for the shrink).
- mw_gen_offset now follows @1807a1a80's order: the reversal (@1807a2a50), then @1806525d0 per polyline (3 points or more): the first
  point kept, a point kept when |p - the last kept| >= tol (1e-8 x the box's diagonal) and farther than 1e-24 squared, the last
  point always (when it is nearer, the last kept one is taken out first) - the tip's (5e-11, 0) of a chamfer with no tip goes, the
  cone runs from the axis (gdb c_rap). The near-collinear removal @18061a550 / @18061acf0 (a chord from the last kept point
  extended while each point it passes lies within tol, squared distance @1806772a0) stays a guard (-1).
- The y-monotone cut: a piece wholly below the cut goes even when it starts below it (gdb c3_rapt: the chamfer's tip line starts
  1e-16 above the cone's start, so the cone is taken first; the old "starts below the cut: -1" guard is gone).
- Corner arcs (@1807a0a20) and overlapping pieces (@1806ff040): not reached by any walker contour the port makes (the tap's and
  the chamfer's flutes offset inwards turn right only; the arbor's outward contour has arcs in the DLL, gdb c_rap, but it has no
  walker segments: no sweepers either way). Left as guards.
- Oracles: mw_general_oracle c_rap, c_rapup, c2_rap, c3_rap, c3_rapt (54/54).

**3. Lathe Verify on the engine: looked at, not started.** McamVerification / VerificationHelper (dotnet mwsimstreammanager):
every stock, lathe too, is a mesh (SetMesh, slot 9) with the DataModel of KinematicTree.UpdatePrecision (1, or 3 when the
precision adjustment factor > 1 / Force5Axis / dexel); turning is the stock's spindle mode, set per step from the move
(StepContext l.542: StockSpindleModeAutoSelect -> 2, else the move's +4; VerificationHelper l.223 `verification.StockSpindleMode`)
and the tool behaviour of a lathe tool (paramAdapter.GetToolbehaviour(IsLatheTool), 10.aj). The decorator slots (vtable
@1809f0740): 10 SetStockCylinder, 37 SetStockSpindleMode, 38 Get, 39 ResetStockSpindleAutoMode, 40 SetStockSpindleAxis, 42
SetTurningRotaryAxis, 44 SetTurningSpindleMode, 47 GetStockIsRotationalSymmetric, 48 / 49 GetRotationalProfile(Linearized), 50
SetStockRevolved. RTTI: mwvRotationalField, mwvInitStockRevolved, mwvRevolvedLinearToolTrace, mwvTurningSpindleState. Not decoded:
what the spindle mode does to a nail field (a revolved trace or the rotational field), the lathe tool's conversion (insert / holder
as machsim tools), the oracle commands for them. The app's lathe Verify stays turnsim.c (simulator.md 14, ours); the lathe parts
have no MW rows yet.

**4. Stock files (looked at):** ubvs MainWindowViewModel: "Save stock as STL" (SelectionMode 7, ApplySaveStockAsStl l.5107) and a
"Serialized Stock files (.ssf)" save (l.5891: MultiVerifier.SerializeCurrentStock(stream) -> decorator slots 266 / 267; load:
DeserializeCurrentStock). Not decoded.

**Per-part table (tb1, scratch mw43 table.sh, app at 9564c79f; all six mill parts, every op):**

| part | moves | DLL volume | port volume | nails diff | maxdz | id diff |
|---|---|---|---|---|---|---|
| buckle-v12 | 17145 | 5201.23438 | 5201.23438 | 0 | 0 | 0 |
| BRACKET4 | 23081 | 10123.1074 | 10123.1074 | 0 | 0 | 0 |
| tramming-rod | 7821 | 41300.1211 | 41300.1211 | 0 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 26998.0996 | 26998.0996 | 0 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 446271.344 | 446271.344 | 0 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 324959.469 | 324959.469 | 0 | 0 | 0 |
| tien (lathe) and the other lathe parts | - | - | - | - | - | - |

(No ours moves on the mill parts; none has a general chamfer or a long rapid on a stock other than 60 wide where the defaults
changed, so the table is unchanged. The lathe parts' Verify is turnsim.c (item 3): no engine rows yet.)

**Oracles (9564c79f):** field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 54/54, chamfer 28/28, drill 24/24,
rapid 40/40, mesh 50/50, thread 34/34, stock 11/11, bull 41/41, cdrill 20/20, tap 54/54 (no KNOWN), compare 18/18, pulldown 21/21.
postreg 0/16.
Suites (NOBUILD=1 after the full tree build, scratch XDG copies): verify_test, lathe_verify_test, opdrag, stockmodel_ui_test,
horiz_test, pencil_test, save_reopen_test rc 0; misc 0/217; stockplanes 0/211; op 2/1219 (area_tool_recalc x2, baseline). No goldens
changed (no scene has a general chamfer mill's rapid; the box-relative defaults change only a stock whose largest side is not 60
without a CollisionTolerance, or a split length below the box's 1e-4: no scene's output moved).

**Next (in order):** (1) lathe Verify on the engine (item 3 above): add the oracle commands (slots 37 / 40 / 42 / 44 / 50, a lathe
tool through machsim's turning tool classes), then gdb what SetStockSpindleMode does to the DataModel 1 field and to a move (the
revolved trace mwvRevolvedLinearToolTrace / mwvRotationalField), port, and add tien.mcam / the lathe parts of formats/lathe.md to the
table (the app's lathe_verify.c is another agent's file: a hook there is needed); (2) the stock files (STL save, .ssf serialize
slots 266 / 267) and the remaining Verify options; machine simulation last. The near-collinear removal @18061acf0 and the corner
arcs / overlapping pieces of the offsetter stay guards until a contour reaches them.

### 10.bk Lathe Verify on the engine: the oracle's spindle commands, what Mastercam sends for a lathe tool (mw-engine-44, 2026-12-22; from mw-engine-43 527469cc, master 69435284 merged)

**Parked (ENG-MX):** 4/5-axis, as 10.bh. No app-path change in this branch (the per-part table is 10.bj's, unchanged).

**1. Which spindle calls Mastercam makes.** McamVerification (mwsimstreammanager) calls only slot 37 SetStockSpindleMode (+296), 38
Get, 40 SetStockSpindleAxis (+320; no caller outside McamVerification), 41 Get and 39 ResetStockSpindleAutoMode (+312;
MachineSimulationPlayer l.1343, on stop). It never calls SetStockCylinder (10), SetTurningRotaryAxis (42), SetTurningSpindleMode (44)
or SetStockRevolved (50): every stock is a mesh (10.ax). Enums (mwentities_full): VerifierStockSpindleMode Off 0 / On 1 / AutoSelect 2;
VerifierStockSpindleAxis X 0 / Y 1 / Z 2. The mode per step (StepContext l.542) is 2 when UbvsIniParams.StockSpindleModeAutoSelect,
else the move's +4. That property is a plain static bool read from UBVS.ini by name (UbvsIniParams static ctor); no UBVS.ini is in
~/mastercam-re/files, so it is false and the mode is the move's +4, i.e. mcverify's spin state (FUN_180037490's text log: 0 "not
spinning", 1 "cutting rotary axis moves", 2 "cutting lathe 2D profile"; sender FUN_18003c890, from FUN_18001b6f0). Not decoded yet:
how machsim maps the spin state to the move's +4 (UBVS::SetLatheSpinState) - 2 would be AutoSelect, not On.
- Engine: mwvEngine_SetTurningSpindleMode @180067990 stores the mode at engine +0x260 -> +0x68 and in the current workpiece's
  +0x158 -> +0x10 -> +4 (mwvTurningSpindleState), records a SetTurningSpindleModeEvent; SetStockSpindleMode @180065d00 forwards
  through the engine's slot +0x160. The CreateVerifier defaults (GETI): mode 2, axis 0 (X), turning rotary axis 0, turning spindle 2,
  GetStockIsRotationalSymmetric 0 (a cylinder mesh); SetStockSpindleMode also sets the turning spindle mode (GETI 45 follows it).

**2. The oracle (tools/peloader/mwv_oracle.c):** `SETI slot value` (an int / enum setter: 37, 40, 42, 44), `GETI slot` (38, 41, 43,
45, 47 the bool), `CALL0 slot` (39, 46). mw_field_cli skips them (no spindle state in the port).
**Finding (oracle, not a decoded rule):** with a revolved milling tool (TOOLS END) on a mesh cylinder, the nails are identical in
spindle modes 0 / 1 / 2, with spindle axis Y or Z, and with SetTurningRotaryAxis 2 + SetTurningSpindleMode 1: new mw_stock_oracle
cases cylsp1 / cylsp2 / cylsp3 (mw_stock_oracle 14/14 with the port, which ignores the mode). So turning is not a property of the stock alone: it
needs the lathe tool (an extruded solid, below). The milling cut goes through mwvMoveIntersection::IntersectLinearMove_DispatchSolid
@1800fb5b0: the tool's solid (+0x10) is visited (slot 6) by the SolidDispatcher (vtable @180a1ca28: slot 1 @180104140 -> @180100da0,
2 @180103fd0 "Unsupported solid definition!", 3 @180103e00 -> @1800fe3d0 (when settings +0x3f8), 4 @180103cd0 (-> @1800fc770 /
@1800fd3a0 / @1800fe3d0 by settings +0xa9c / +0xa9e and @1802508a0), 5 @180103ec0, 6 @180103f40; which slot is which solid kind is
not decoded). The turning cut of an extruded tool is the next thing to find there (start from slot 1..6 with a TOOLEXT case under gdb).

**3. What Mastercam sends for a lathe tool (decoded, mcverify / machsim; not ported).**
- mcverify FUN_180016a10 (the lathe op's tool set-up; sets +0x1368 +0x18 = 1): FUN_180016900 builds the tool (CMachineWorksManager
  FUN_180006c00, then FUN_180007fd0 -> FUN_180008200: LATHETOOLCLASS::SetInfo (op +0x544), SetOpAngles, SetToolCenter, then by
  ToolType(1, 0): FUN_180007690 (type 4, drilling) or FUN_180007e20 (the insert); the holder FUN_180007a90 / FUN_180008050), then
  sends the tool with FUN_1800070e0(tool, 1, frame, &vector, 1) and the holder with FUN_1800070e0(holder, 0, ...).
- The insert (FUN_180007e20): CalcToolCenter, MakeGeo(0) (the app has it: lathe_toolgeo.c ltg_make / LstTool.insert), the
  boundary ents (LATHETOOLCLASS +0xb10, count +0xb64) oriented by Orient(0, 1, 0) (BOUNDARYCLASS::GetFromBdryEnts into boundary
  0x16), ForceDirCCW, LatheBdryToEntPtr -> ents (+0x30, count +0x38, 0x2938-byte ent records); extrusion vector (+0x50) = (0, 0, t),
  t = INSERTCLASS::Thickness(insert +0xaf0, IsMetric), negated when InsertUp; ToolType 5 (custom): t = 0.75 x
  FakeCustomHolderThickness when that is nonzero and below 5 mm / 0.1875 in, else 5 / 0.1875. Message: "Define tool (extruded)"
  (FUN_18003ed50; log FUN_180037c70); the vector passed is the tool's +0x1368 +0x30.. (ToolType 5 with ToolType(1, 0) 4: |the ents'
  y extent| on all three).
- The holder (FUN_1800070e0 with 0): extruded (FUN_18003e640, with a /20 shrink of the thickness at +0x60 moved onto the ents of
  type 2 / 4) or the round shank (CRoundShankLatheHolder, FUN_18003e7e0).
- machsim: "UBVS::SetToolRevExt" -> mcamConvertors::mwToolConvertorRevExt (vtable @180ce4a08, slot 1 @1801a3830 -> @1801a4580):
  the contour list (+0x28, offset by -(+0x10) when |+0x10| > 1e-12 via @1803279a0 / @1803b61b0); +0x108 = isRevolved: 0 -> an
  mwExtrudedSolidDefinition<double> (@1803ccdb0(contours, units, the vector negated (+0xf0 / +0xf8 / +0x100))) -> mwToolPartDefinition
  (@1803fb060) -> the tool @1803faa10 (0x70 bytes; holder, units); 1 -> @1801a5480 (revolved, +0xe8 / +0xe0 / +0xd8). The
  ents -> mw2dContour conversion is @1801a1ae0 (seen in the lathe handler @180190760, stride 0x2938). RTTI found in machsim:
  mwTriangle- / Diamond- / Parallelogram- / Square- / Round- / GrooveTurningTool (vtables @180d45620 / 457a0 / 45910 / 45a90 /
  45d70 / 461e8) exist but Mastercam's Verify path builds the generic extruded tool above.
- machsim's lathe components (mcamConvertors::mwLatheHandler vtable @180ce0230; slot 2 @180190760 the stock / component profiles,
  slot 3 @1801904d0 a chuck-like component (+0x20 / +0x28 halves, +0x30 - +0x40), both to the listener's +0x1d0) are not the tool.

**Next (in order):** (a) an oracle TOOLEXT command that builds the tool as machsim does (fake 0x2938-byte line / arc ents ->
@1801a1ae0 -> @1801a4580 with the convertor's fields, or the mw2dContour list directly -> @1803ccdb0 -> @1803fb060 -> @1803faa10),
then SetTool (slot +200) - check the object against a gdb dump of the real path if one can be had; (b) gdb which SolidDispatcher
slot the extruded tool takes and what the spindle mode / axis does there (expected: the swept insert revolved about the spindle axis);
(c) machsim's SetLatheSpinState -> the move's +4, the lathe matrix (SetLatheDefinition: lathe X / Z axes, origin), so the frame the
moves arrive in; (d) port, hook in lathe_verify.c (minimal, listed), lathe rows in the table (tien and formats/lathe.md parts).
Then 2) Save stock as STL / .ssf, 3) the remaining options, 4) machine simulation, as in the brief.

**Per-part table:** unchanged from 10.bj (no app-path change); lathe rows still "-".

Scratch mw44: rtti.py / vt.py / vtname.py (machsim / mwverifier RTTI -> vtables -> class names), lh1.c (lathe handler), rx1-2.c
(RevExt convertor), mv1-5.c (mcverify lathe senders / tool build), sp1.c (engine spindle setters), dsp1-2.c (solid dispatcher), e1/
(spindle cases).

**Oracles (mw-engine-44):** field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 54/54, chamfer 28/28, drill 24/24,
rapid 40/40, mesh 50/50, thread 34/34, stock 14/14 (cylsp1-3 new), bull 41/41, cdrill 20/20, tap 54/54, compare 18/18, pulldown 21/21.
No app source changed: postreg / suites not re-run (10.bj's stand).

### 10.bl Lathe Verify: the oracle builds Mastercam's extruded lathe tool through machsim's converter; Mastercam's lathe Verify is DataModel 3 (dexel) with the turning field (mw-engine-45, 2026-12-22; from mw-engine-44 2b9ec9bf, master 69435284 merged: up to date)

**Parked (ENG-MX):** 4/5-axis, as 10.bh. No app-path change in this branch (the per-part table is 10.bj's, unchanged).

**1. Oracle `TOOLEXT t n {L x0 y0 x1 y1 | A cx cy r sa sw}... [units] [id]` (tools/peloader/mwv_oracle.c, user answer (A)).** Fake
0x2938-byte Mastercam ent records (line: +0 cls 2, +0x68 / +0x80 the ends; arc: +0 cls 4, +0x68 / +0x80 the ends, +0x98 centre, +0xb0
radius, +0xb8 / +0xc0 start / sweep in radians - mcam_load.c's A_ID layout) go in a "Define tool (extruded)" message as mcverify
FUN_18003ed50 builds it ({+0 1.0, +0x20 ents, +0x28 short count, +0x30 the vector argument, +0x48 .. +0x58 the tool's +0x50 vector (0, 0,
t), +0x60 isRevolved 0, +0x64 -1}); machsim's real code does the rest: the SetToolRevExt handler's convertor @1801a2d40 (vtable
mwToolConvertorRevExt @180ce4a08; ctor found by the vtable's lea sites @1801a2d82; the handler @180198f00 logs "UBVS::SetToolRevExt
isRevolved="), the ents -> contour @1801a1ae0 -> @18083e530 / @18083e490 / @18084d230, then slot 1 @1801a3830 -> @1801a4580 (extruded
definition @1803ccdb0, @1803fb060, the tool @1803faa10 with the holder, as TOOLS's) -> SetTool (slot 25).
- @18083e530 runs through Mastercam's database and chaining (MCCore store_ent / delete_ent / has_db_changed / set_db_unchanged /
  main_attrib, add_curve_to_chain / RecordBoundaries_Add_Chain / append_chain_ent / end_of_chain / free_chain / chain_to_ctour_array /
  tol; Mastercam.dll Planes / GetActiveViewNo / SetActivePlane / curve_chord_dev). Those imports are answered in mwv_oracle.c's import
  hook (HARNESS, documented there): each ent copied as its own DB_LIST_ENT (+0x10 = the ent), the chain = the ents in the order given,
  chain_to_ctour_array's records 1 .. n carry type 'L' / 'A' (+0x21) and the DB_LIST_ENT (+0x28). What machsim reads from them is
  only the type and the ent: the line @18084cdc0 -> @1808472e0 (ent +0x68 (x, y) -> +0x80 (x, y), scale 1), the arc @18084cd00 ->
  @180846d90 (centre ent +0x98 / +0xa0, radius +0xb0, start +0xb8, sweep +0xc0); then @18083fe90(contour, 1e-6) and @1801a1bb0's checks
  (closed within 1e-6: else error 0x1a; @1803f49c0 self-intersection: error 0x1b). Layout facts machsim needs: CHAIN +0 the first
  CHAIN_ENT; CHAIN_ENT +0 int (0 counts for @18084cc40, which needs one), +8 flags (bit 0), +0x30 next. tol = 5e-5 (mccore default).
- Checked: `TOOLEXT 4 3 L 0 0 10 0 L 10 0 5 8 L 5 8 0 0` builds and cuts (cube 60 x 60 x 30, DataModel 1, CUT -20 30 25 -> 80 30 25:
  removed 1200 = 121 x 8 nails x 5 deep: the contour (x, y) lies in the tool's XZ plane - contour y = tool z, the cut's lowest point at
  the move's z - and the extrusion t = 4 runs along -Y (nails y 26 .. 29.75 at y 30)). Not yet checked against a gdb dump of the real
  Mastercam path (machsim only runs inside Mastercam).
- The extruded tool's intersection goes through the SolidDispatcher's slot 4 @180103cd0 (gdb, the only slot hit; @1800fc770 /
  @1800fd3a0 / @1800fe3d0 by settings +0xa9c / +0xa9e / +0x3f8). That path is the move intersection, not the turning.

**2. Turning needs DataModel 3, and Mastercam picks DataModel 3 for every job with a lathe op (decoded).**
- Oracle (scratch mw45 x1): a mesh cylinder about X through the origin (r 10, x 0 .. 40, 48 sides), the TOOLEXT triangle, CUT 10 0 8 ->
  30 0 8. DataModel 1: the same nails in spindle modes 0 / 1 / 2 (also for a Z cylinder off the axis; GETI 47 = 0). DataModel 3: mode 0
  = milling (MESH volume 12329.895), modes 1 and 2 (auto) = turning (GETI 47 GetStockIsRotationalSymmetric = 1, MESH 26880 triangles,
  volume 9293.46432; the uncut turned stock 12530.5124 = the 48-gon's volume, so 3237.05 removed: about the revolved band r > 8, x 10 ..
  40). Spindle axis Z (SETI 40 2) on the X cylinder: not symmetric (GETI 47 0) and the stock's mesh comes back empty.
  Strings: mwvConvert3dToRotational ("Converting from milling to turning" @1801eb360, "... turning to milling" @1801f0900, IsRotational
  @1801fe3b0 / @1801fedb0), mwvTurningIntersector, mwvRotationalProfileExtraction.
- Which DataModel Mastercam uses: SimulationStream.SelectEngine(useDexelblock) (10.bg 4) gets use5axis from machsim's
  mwSessionHandler slot 3 @1801960b0 ({+0 use5axis, +1, +4 count, +8 moves, +0xc lathe, +0xd wire}). The sender is mcverify
  FUN_180011b70 (l. "FUN_180030940(verify_include_ghosted_ops, verify +0x47c, ..)" then FUN_18003afe0 with {+0 complex, +4 the op
  count, +8 the move estimate, +0xc lathe, +0xd wire}; logged by FUN_180036eb0 "Use complex engine for %d operations"). **FUN_180030940**
  (the op scan, every op with +0x95 set and opcode != 0x8b, ghosted only with verify_include_ghosted_ops) sets complex = 1 when any of:
  the ops' views (op +0x572) differ; an op has +0x958 (a rotary axis); op_is_any_multiax; opcode 0x1a0; **op_is_lathe** (also the
  +0xc flag); op_is_wire (+0xd); the tool type (op +0x2e4) is 0 with opcode != 0x11, or 7 / 14 / 16 / 18 (mask 0x54080); or (with no
  complex yet, verify_stock_source 1 / 2 and the active machine group) the group's +0x8aa view differs from the ops' view or is not 1.
  Otherwise complex = (verify +0x47c in 2 .. 4). verify +0x47c (FUN_1800260a0 / its init) = the machine group's stock shape +0x1264
  (0 / 1 / 2 / 3), forced 1 for 0 when GetProdEnableBits & 0x120. So: **every lathe part runs DataModel 3**, and so do mill parts with
  several tool planes, a rotary axis, slot mills (14) etc., or a stock shape 2 / 3. **Not checked yet: whether any of the six mill
  parts of the table hits one of these** (they were compared in DataModel 1, the app's choice) - next item (a).
- The per-move spindle mode: machsim's SetLatheSpinState handler @180192930 (strings @180ce0358 "not spinning", "spinning fast" for
  state 2, "spinning slow" for state 1; mcverify's states 0 not spinning, 1 rotary axis moves, 2 lathe 2D profile) calls the listener's
  verifier object +0xf0 with (state == 2) when state != 1 (state 1 leaves it). So a lathe profile move = spindle on, state 0 = off.
  The listener end (+0xf0 -> the managed move's +4) is not traced yet; with UBVS.ini absent StockSpindleModeAutoSelect is false (10.bk).
- SetLatheDefinition (handler @1801927a0, log "UBVS::SetLatheDefinition matrix="): the message's +0x18 .. +0x24 (4 x 4 bytes) and
  +0x28, the matrix built by @1801a0d40(msg) and passed to the listener +0x1b8 - not decoded.

**The rule on the table's mill parts (scratch mw45 cplx.py, op records of the files; op +0x95 is a run-time flag, 0 in files, so
every op counted):** all six have one tool plane (view 1), no rotary axis, no multi-axis / wire / lathe op, tool types 3 / 10 / 12
only - no op flag. That leaves the stock shape: the two PCR racks have a solid / STL stock (10.ax), shape 2 keeps complex = 1, so
**Mastercam would run the PCR racks in DataModel 3** (shape 3, a file, is reset to 0 / 1 when mcverify's DAT_18005ff40 is 0 and
+0x47c > 2: l. "if (DAT_18005ff40 == 0 && 2 < +0x47c)"; not decoded what that flag is). Their rows compare the port with the DLL in
DataModel 1 (still a valid check of the DataModel 1 port, but not the model Mastercam uses for them) - to settle with the stock
shape each file holds (mcam_load.c f->stock_shape) and DAT_18005ff40.

`tools/tests/mw_lathe_oracle.sh OUT` (new): the DLL side only (TOOLEXT builds; DataModel 1 the same in modes 0 / 1; DataModel 3 mills
in mode 0, turns in 1 / 2), against the values recorded here: 5/5.

**What the port needs (not started):** DataModel 3 itself (mwvExtFieldWorkpiece, 10.bg 4: 1500+ functions, parked with 4/5-axis under
ENG-MX for the mill side) and its turning (mwvConvert3dToRotational, the rotational field, mwvTurningIntersector). The lathe parts cannot
get engine rows from the DataModel 1 port: the app's lathe Verify stays turnsim.c (ours). **Question for the user (below).**

**Per-part table:** unchanged from 10.bj (no app-path change); lathe rows "-" (DataModel 3 turning not ported).

**Oracles (mw-engine-45, the import hook added):** field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 54/54,
chamfer 28/28, drill 24/24, rapid 40/40, mesh 50/50, thread 34/34, stock 14/14, bull 41/41, cdrill 20/20, tap 54/54, compare 18/18,
pulldown 21/21; lathe (DLL only) 5/5. No app source changed: postreg / suites not re-run (10.bj's stand).

Scratch mw45: xref.py (rip-relative lea / mov sites to an address), funcof.py (the .pdata function holding an address), gh.sh / gq.sh /
fn.sh (as mw44, paths updated), d1-d9.c (machsim: the RevExt handler / ctor, SetLatheDefinition / SetLatheSpinState, the ents ->
contour chain, the element builders, SelectEngine handler), c2.c (mwverifier: the milling -> turning conversion's callers), mv6-11.c
(mcverify: the engine log, the op scan FUN_180030940, its caller FUN_180011b70, verify +0x47c), x1/ (the TOOLEXT / turning cases).

**Next (in order):** (a) evaluate FUN_180030940 on the six mill parts (op +0x572 views, +0x958, tool types +0x2e4, opcode, the
machine group's stock shape +0x1264): any that is "complex" runs DataModel 3 in Mastercam and its table row is not the right
comparison; (b) by the user's answer: DataModel 3 + turning (start: mwvConvert3dToRotational @1801eb360's input / output under gdb with
the x1 cases, the rotational field's layout, mwvTurningIntersector), or keep turnsim.c; (c) the listener's +0xf0 (spin -> the move's
spindle mode) and SetLatheDefinition's matrix; (d) stock STL / .ssf (slots 266 / 267), the remaining options, machine simulation.

### 10.bm DataModel 3 (MW-DM3): the architecture map; slice 1 started - the dexel stock from a cube, bit for bit (mw-engine-46, 2026-12-22; from mw-engine-45 41b46a2c, master a92902fc merged)

**Parked (ENG-MX):** 4/5-axis toolpaths, as 10.bh (tilted moves in DataModel 3 too). In scope (MW-DM3): the DataModel 3 field, its
3-axis cuts in any tool plane, turning. No app-path change in this branch (the per-part table is 10.bj's, unchanged).

**1. The architecture map (decoded: gdb dumps of the oracle + Ghidra ghidra_mw; scratch mw46 e1-e5.c, dx.py, stk.py).**

*The workpiece.* Verifier::mwvExtFieldWorkpiece (vtable @180a39ed8, 43 slots, 0x198 bytes; ctor @1801bb010, which sets +0x183 = 0 and
+0xb4 = 2). Two creators: @180407840 (new + @1801c5e90(wp, 1): **tri-dexel**, +0x183 = 1, what DataModel 3 builds for a cube / mesh
stock, gdb) and @1804078b0 (@1801c5e90(wp, 0): one field only - which job takes it: not decoded). It has the DataModel 1 workpiece
interface (the same slot numbers as mwvFieldWorkpiece @180a73ce8: 8 Init, 10 AddVolume, 22 volume, 27 / 29 / 33 / 41 shared), but its
cut slots 17 - 21 are NOT the cut path (callmap: never hit by a DataModel 3 CUT; see "cuts" below).
- +0x168 / +0x170 / +0x178: three **mwvListSurface** dexel fields (vtable @180a13ae8; ctor sites @1800cf8a0 / @1800cfe30), +0x168
  dexels along z over (x, y), +0x170 along x over (y, z), +0x178 along y over (z, x). With +0x183 = 0 only +0x168 exists.
- +0x120 / +0x128 / +0x130: the volume calculators of the x / y / z fields (@18025e040, the DataModel 1 class: 10 x 10 cell blocks,
  set up by @1801c3500 from each field's +0x6c scaling). +0x18 the initial volume (Workpiece::Initialize @18011b650, as DataModel 1).
- +0x48 .. +0x94 a copy of the grids (+0x50 .. +0x70: origins and lengths; +0x80 .. +0x88 the box lengths; +0x94 the precision
  @1801c3700).
*A dexel field (mwvListSurface, mwvListSurface.cpp).* +0x60 .. +0x68 the three extended lengths; +0x6c na, +0x70 da, +0x74 la, +0x78 a0,
+0x7c nb, +0x80 db, +0x84 lb, +0x88 b0 (the two grid scalings; +0x8c / +0x90 na / nb as floats); +0x94 dc, +0x98 nc, +0x9c c0 (the dexel
axis); +0xa0 min(da, db); +0xa4 the largest of the far corners. +8 / +0x10 the cells: nb x na pointers (cell ib * na + ia, @1800d0700,
which also un-shares the cell, @180053080), each to a std::vector of **0x2c-byte endpoint records - the DataModel 1 nail's layout**
(t = c - c0 at +0, id +4, normal +8 .. +0x10 in the field's (a, b, c) frame, +0x14 .. +0x28 as the nail), two per material interval
(start with normal (0, 0, -1), end with (0, 0, 1)). +0x128 the shared default interval (@1800d1260: [max(lo, 0), max(hi, lo)]), +0x130
the shared empty cell. "Precision is too high" when na x nb overflows (@1800d1a00).
*Init (slot 8, @1801c2c40; objdump: all float).* L = box sides; "Too thin stock!" when min / max < 1e-4; each side at least max x 1e-4;
p_axis = min(precision, L / 2); c = p_axis x 0.143497f (@0x180a3a7a4); origin = min - c; extended length E = c x 2 + L; n = @1801bc890(E,
p_axis) (floor(E / p) + 1, at least 2); d = E / (n - 1). So the grid overhangs the box by 0.1435 of a cell each side and **the border
cells are outside the stock** (empty after a cube). Branches not taken with the engine's settings (to confirm with SETTINGS, below):
+0xa9a (odd counts, length (n - 1) d) and +0xabc > 1 (the longest axis' precision scaled when it is over twice the shortest); a flag
argument (param_4) goes to @1801c3700 with the plain box. Then @1801c3700 -> @1800d1a00 per field (z: (x, y; z), x: (y, z; x), y: (z, x;
y)).
*Fill (GeoDispatcher vtable @180a3a428):* 0 @1801c7b30 revolved, 1 @1801c6f90 offset mesh, 2 @1801c6ce0 mesh (a box -> "Box assumed"
-> the cube; else mwvMeshImport.cpp @180410a30(mesh, wp, flag): @180410cc0 the rasterizer, @18059d3d0 / @18059cbe0 "Detected open Z-bottom =>
closing.", @1805a5000 per field, @1802b64b0, @1800c4200: not decoded), 3 @1801c6ac0 (cylinder?), 4 @1801c6900 cube:
per field @1800d2980 (every cell = the default interval [lo - c0, hi - c0] along its axis) then @1800d08b0 (cells with
ceil((lo - a0) / da) > ia or ia > floor((hi - a0) / da), the same in b, emptied; float difference, double division).
*Volume (slot 22 = thunk -> @18025df60):* the slot +0x130 flush (below) first, then each field's @18025d7d0 (blocks of 10 x 10 cells:
sum over the cells (a outer, b inner) of end - start of each interval, x da, x db; the blocks summed in index order, only the blocks in
the dirty box recomputed) and ((z + 0) + x) + y, / 3 (objdump @18025df9e ..). A 10 x 6 x 4 box at 0.5 gives 210.288818 (the mesh says 240):
DataModel 3's volume is the dexels' own, not the box's.
*Cuts (gdb: a hardware watchpoint on a z cell, then a stack scan):* DataModel 3 buffers them: CUT returns rc 0 and the cells change at
the next flush (slot 38 @1801bbba0 = the workpiece's +0x130, from the volume / the mesh). Chain: @1801bbba0 -> @180269290 ->
@180332c90 -> @18032dea0 -> the intersector loop @1804c1870 (the DataModel 1 tool intersectors; here their slot 2 (+0x10) = mwvSolidIntersector's
@1805beda0, the pending-stamp flush that DataModel 1 runs through the workpiece's slot 0x130 too, 10.aw) -> @18048bcc0 (the border
grid's slots 7 / 4 / 9 / 5) -> @18048a4a0 -> @180408010: walks the grid's list of nail hits (+0 ia, +4 ib, +0x10 .. the normal, +0x2c
the move, +0x48 next; mwvNailCallbackCaller / mwvNailCallbackDoNothing) and writes them into the cells (@1800d0700 un-shares). So the
z field takes the DataModel 1 kernels' per-nail hits (the same intersectors, sweepers and border grid @18048b050 of mw_cut.c /
mw_cone.c), turned into interval subtraction by the workpiece's callback instead of @1804d23c0's nail lowering. Not decoded yet: the
hit record, the subtraction (@180408010's body), and how the x / y fields are cut (another grid per field in its own frame, or a
general kernel).
*Display:* Render (slot 211) goes through mwvExtFieldRenderManager (mwvFieldSubVolumes3d<..., RefinedTriangles> vtable @180a12e38,
@1801f1cc0 / @1801b3ee0 ..) and, when settings +0x5b2, a GL capability check (@180427140 -> mwGLFunctions @180839c70 / @180839ea0 ->
wglGetCurrentContext): the oracle aborts there (OPENGL32 not answered) - RENDER in DataModel 3 needs a harness answer (no context =
"GL context not selected") and the question whether Mastercam's GPU path changes the triangles. GetMesh (slot 18) works in the oracle
(box 10 x 6 x 4: 269 points / 406 triangles, volume 240).
*Turning:* mwvConvert3dToRotational (@1801eb360 milling -> turning, @1801f0900 back), mwvRotationalField, mwvTurningIntersector,
IntersectTurningMove's SolidDispatcher (vtable @180a1c820), mwvUpdatebleTurningField (@180a3ca30), mwvTurningFieldWithoutExtField
(@180a542a8), StockIsInTurningModeVisitor (@180a38378), mwvChunkDetectionDexelModels<mwvRotationalField / mwvExtFieldWorkpiece>: not
started (10.bl 2).
*What DataModel 1 code is reused:* MwNail (the record), @1801bc890 (the count), the volume calculator's blocks (@18025e040), the tool
objects and sweepers (mw_cut.c / mw_cone.c / mcam_holder.c: the intersectors' construction is shared, only their dexel slot differs),
the box test of a mesh stock (@18011a4c0, mw_mesh_is_box). New: the three fields, their fill / rasterizer, the dexel kernels, the
deferred-cut list, the renderer (RefinedTriangles), turning.

**2. Slice 1 (stock creation), first part: ported and identical.** viewer/mw_dexel.c / mw_dexel.h (Init, the cube fill, the volume, the
DEXELS dump); tools/tests/mw_dexel_cli.c; oracle `DEXELS [file]` (every field's header and every record) and `SETTINGS off n` (bytes of
the engine's settings block @1800dbda0) in tools/peloader/mwv_oracle.c; tools/tests/mw_dexel_oracle.sh OUT: 10/10.
Not linked into the app (no caller yet).
- Checked (mw_dexel_oracle 10/10, every header field and every record, both volumes, to the bit): cubes 10 x 6 x 4 @0.5, 100 x 50 x 20
  @0.5, odd / negative / fine (0.1) / thin (0.5 wide) / coarse (precision 3 > half a side), reversed corners (cube_rev: Init gets the
  ordered box, the cube object keeps the corners as given and fills nothing - volume 0 in the DLL too), and two SetMesh boxes (the
  box test @18011a4c0, "Box assumed").
- Settings with the oracle's engine (SETTINGS): +0xa9a 0 and +0xabc 1.0f (the two Init branches not taken), +0x5b2 1 (Render's GL
  check is taken), +0xa46 0 (no CUTSIM log).

**3. The mesh stock in DataModel 3 (decoded the entry; not ported).** GeoDispatcher slot 2 -> mwvMeshImport @180410a30 -> @180410cc0:
tri-dexel -> @1805a46c0 -> @1805a0290(mesh, ..., x field, y field, z field, progress) (OpenMP: per-thread hit buffers of 400 / 0xc0-byte
records, @18059d520 set-up, @18059ba70 per field; the oracle runs it with one thread); one field -> @1805a20e0; +0x162 set ->
@1805a3560; then "Detected open Z-bottom => closing." (@18059d3d0 / @18059cbe0) and @1805a5000 per field. Its records differ from the
cube's: +0x1c is 0 (not 0x100) and the normals are the triangles' (oracle, the 48-gon cylinder r 10 along x at 0.5: z cell (40, 20)
[0.0717, 20.0717], end normal (-0, 0.0654, 0.99786); 6162 / 2456 / 6162 records; volume 12416.0547 against the 48-gon's 12530.5).
This is the next piece of slice 1: every lathe stock and the PCR racks' STL stock arrive as meshes (10.ax, 10.bk).

**Slice status (MW-DM3):**

| slice | status |
|---|---|
| map | this section (data structures, the field layout, cut chain entry, display entry, turning classes, reuse) |
| 1 stock | cube + box mesh: ported, identical (10/10); mesh import @180410a30: entry decoded, next; cylinder slot 3 / revolved slot 0: not started; GetMesh / Render (mwvExtFieldRenderManager): not started (Render needs a harness answer for wglGetCurrentContext) |
| 2 3-axis cuts | chain to @180408010 found (deferred: applied at the flush @1801bbba0); the hit records, interval subtraction and the x / y fields' kernels: not decoded |
| 3 turning | not started (10.bl 2's oracle cases are the start) |
| 4 app path | not started: verify.c / cui_verify.c must pick DataModel 1 or 3 by FUN_180030940; the stock shape of the PCR racks (mcam_load.c f->stock_shape, op_group +0x1264) and DAT_18005ff40 still to check |
| 5 per-part DM3 rows | none yet (no DataModel 3 cut) |

**Per-part table:** unchanged from 10.bj (no app-path change; the PCR racks' rows are DataModel 1 comparisons, Mastercam would run
them in DataModel 3 when their stock shape is 2, 10.bl); lathe rows "-".

**Oracles (mw-engine-46, 03186bb2):** field 7/7, cut 82/82, cone 66/66, arbor 58/58, holder 98/98, general 54/54, chamfer 28/28,
drill 24/24, rapid 40/40, mesh 50/50, thread 34/34, stock 14/14, bull 41/41, cdrill 20/20, tap 54/54, compare 18/18, pulldown 21/21;
lathe (DLL only) 5/5; dexel 10/10 (new; oracle_record.sh now runs mw_lathe_oracle and mw_dexel_oracle too).
No app source changed (mw_dexel.c has no caller in the app): postreg / suites not re-run (10.bj's stand).

Scratch mw46: e1-e7.c (Ghidra: the workpiece's slots, Init deep, the cut / render chains, the ctor and creators, the mesh import), dx.py
(gdb `dx`: the workpiece and its three fields; `wc SUB IDX`: a watchpoint on a cell), stk.py (gdb `stk N`: return addresses on the
stack), gq.sh (gdb on the oracle with commands), c1/ (the cube / cut / render cases), m1/ (the mesh cylinder), init.s / vol.s (objdump).

**Next (in order):** (a) the mesh import @1805a0290 (one thread, as the oracle) + its post passes, against DEXELS on cx.stl, the
racks' STL and a lathe stock; (b) GetMesh of a dexel stock (slot 18, the STL export: no GL) then Render (mwvExtFieldRenderManager,
RefinedTriangles; decide the GL answer first - question 2 below); (c) slice 2: gdb the hit list into @180408010 for a flat end mill
in Top, the subtraction, then the x / y fields; (d) turning (@1801eb360 with 10.bl's x1 cases); (e) slice 4: FUN_180030940 in
verify.c / cui_verify.c (the files' stock shape, DAT_18005ff40), the lathe_verify.c hook.

**Questions for the user:** (1) none blocking slice 1. (2) DataModel 3's Render runs a GL capability check (settings +0x5b2 = 1,
@180427140 -> wglGetCurrentContext) that the oracle cannot answer yet. Options: (A) the harness answers "no context" (the DLL's own
fallback, "GL context not selected") and the port follows that path; (B) give the oracle a real offscreen GL context (Mesa) and see
whether the GPU path changes the triangles Mastercam gets; (C) display a dexel stock from GetMesh (slot 18, no GL) instead of Render.

### 10.bn DataModel 3: the mesh import ported (21/21 with 11 meshes); the oracle gets a real GL context, Render's triangles do not change (mw-engine-47, 2026-12-22; from mw-engine-46 077990a8, master a92902fc merged: up to date)

**1. The mesh stock (slice 1): ported, identical (mw_dexel_oracle 21/21, every record of the three fields and both volumes).**
viewer/mw_dexel.c `mw_dexel_add_mesh`; the CLI's `STL` (tools/tests/mw_dexel_cli.c, the oracle's read_stl / make_mesh). The chain, all
decoded (scratch mw47 f1-f6.c, d650.c):
- GeoDispatcher slot 2 @1801c6ce0 (not a box, @18011a4c0) -> @180410a30(mesh, wp, wp +0x161 (gdb: 1)) -> @180410cc0: +0x183 set and
  +0x162 0 (gdb) -> @1805a46c0 -> @1805a0290(points, triangles, mesh box, x field +0x170, y +0x178, z +0x168). One field (@1805a20e0)
  and +0x162 (@1805a3560): not ported (not taken).
- @18059d520: per field the default interval (@1800d1260), MinNail (@1800d14e0: one record at box min - c0, normal (0, 0, -1), +0x1c
  0x100) and MaxNail (@1800d13d0: at box max - c0, (0, 0, 1)) - the sentinel cells +0x138 / +0x140 (+0x128 full, +0x130 empty).
- @18059d650 (the OpenMP loop) per triangle: points + (-x0, -y0, -z0) of the z field (floats); masks (movmskps): an axis whose three
  coordinates are equal, A on the box's low / high face. No constant axis: the triangle into the x field (frame (y, z, x)), the y field
  ((z, x, y)) and the z field ((x, y, z)), each with its stored face vector permuted and normalized (float sqrt through a double);
  points scaled (double)(a - a0) x (na - 1) / la, b likewise, c as is. A constant axis: only that axis' field: on the low face
  @18059b3b0 (corner sort, nz 0 draws nothing, @18059a8d0 = @1805a67f0's stepping calling slot 2), the high face @18059b540
  (@18059ae40, slot 3), else the plain rasterizer.
- **The rasterizer is DataModel 1's template** (mwTriangleToHeightFieldRasterizer: @1805a74b0 / @1805a67f0 / @1805a6d90 are shared by
  every instantiation and call the slot through the vtable), so mw_field.c's ras_tri / ras_flat / ras_slope now take a slot
  (`mw_ras_triangle`, a callback; DataModel 1 unchanged: mw_stock_oracle 14/14). mwvListSurface::Rasterizer (vtable @180aac638): slot 1
  @1805a4dd0 -> @1800d2f50 (the cell @1800d0780 un-shared @1800d2600, the hit appended by ListSurfaceCopy slot 4 @1805a50d0 =
  push_back: t, id -1, the normal, +0x14 0, +0x18 -1, +0x1c 0, +0x20 -1, +0x24 / +0x28 0); slot 2 @1800d2e90 (empty -> MinNail,
  MaxNail -> full, an own cell gets a MinNail copy through @1800d2b00); slot 3 @1800d2d40 (the mirror).
- One thread: @1805a59e0 swaps the copy's cells in; @1800d0510 gives MinNail / MaxNail cells their own copies.
- @18059d3d0 / @18059cbe0 (only with wp +0x161): any 2 x 2 z cells with one record each -> every one-record z cell: normal unit, nz > 0
  (or 1e-4), a start at box zmin - c0 in front when it is below the record, else the cell emptied (case stl_cyl_open).
- @1805a5000 per field (z, x, y) with settings +0x9d0 (oracle SETTINGS: 2) -> @1805a4f40 per cell: std::sort (@1800b53c0, msvcr120's
  introsort, ported whole; comparator @1805a5280: t, then start before end), @1805a4750 (near duplicates within 1e-4f of the same kind
  erased), mode 2 @1805a4810 (normals unit and oriented by position from the end when the first is an end, else from the front;
  |nz| <= 1e-4 -> +-1e-4; an odd count gets a closing record 1e-6 |t| outside). Modes 0 / 1 (@18059ce50, @18059cf10, @18059d100,
  @18059cfc0) ported too but not checked (the engine uses 2).
- **AddVolume's last step** (slot 10 @1801bb850 -> @1801bbc60): every field clipped along its axis to the workpiece box (wp +0x78 ..,
  @1800d0390 -> @1803122b0: @180312190 above (an end cut to the bound, normal (0, 0, 1)), @1803122e0 below (a start set to the bound,
  normal (0, 0, -1)), the shared default interval too) and trimmed across (@1800d08b0). This is where a hit exactly on the box gets
  (0, 0, -1) (found by a watchpoint, cx.stl's bottom edge). Applied after the cube fill too (no change there: 10/10 still).
- Checked: cx.stl (cylinder along x, the lathe stock's shape), a 37-gon bar along x, a stepped lathe-like bar (r 25 / 15), cylinders
  along z (48 / 37 sides), an open-bottom cylinder, a cone, a wedge, a sphere with pole triangles, a stepped block, a rotated box, plus
  the 10 cube / box cases. The PCR racks' stock is a Stock Setup box (10.ah), which DataModel 3 fills as the cube ("Box assumed", the
  box cases); a solid stock (MW-SOLID) arrives as our mesh and takes this importer.
- **Threads.** The oracle's vcomp runs one thread; Mastercam runs the loop on several. Read @1805a55d0 (the merge): per cell the
  threads' copies are joined in thread order (static chunks of the triangle list, so the hits keep the triangle order) and the
  sentinels combine (MinNail + MaxNail -> full; MinNail into an own cell inserted in front, MaxNail at the back). The result can differ
  from one thread only when a face sentinel and a hit of the same kind lie within 1e-4 (the duplicate kept is the first after the
  stable sort). Not ported (one thread, as the oracle); a harness limit to keep in mind.

**2. Render's GL check (answer (B) done).** tools/peloader/mwv_gl.c gives the DLL OPENGL32: a real offscreen GL compatibility context
(EGL surfaceless via dlopen, Mesa's vendor by default - llvmpipe GL 4.6; MWV_GL=egl-any lets glvnd choose (the NVIDIA GTX 1660 here);
MWV_GL=none = no context), created on the first wgl call, a 1024 x 768 FBO bound, every gl* name (the 8 imports + wglGetProcAddress;
mwv_gl_fns.h generated from the GL headers) a Microsoft-ABI wrapper; MWV_GL_LOG logs the calls and the triangles of any draw.
Result: with the context @180427140 returns 1 and the render manager is built with gpu = 1 (@1800c6aa0 -> @1801e7400, its +0x28 = !gpu;
gdb), and RENDER (slot 211) hands Mastercam's renderer **the same triangles, bit for bit**, as with no context (a DataModel 3 cube: 48
triangles; cx.stl cut by a flat end mill: 12 batches, 23088 triangles; Mesa, NVIDIA and none identical). The DLL makes no GL draw call
in Render (it asks glGetString once and gluBuild2DMipmaps / gluErrorString / gluPerspective, which stay NULL: glu32 is not provided).
So the port follows the one path. Where the GPU flag is read (+0x28 of the 0xe0 object, its mwGLBufferRenderer at +0xa0): not decoded;
in these cases it changes nothing Mastercam's renderer (SimStreamAbstractRenderer) receives. GetMesh (slot 18) does not touch GL. Render / GetMesh of a dexel stock (mwvExtFieldRenderManager / mwvFieldSubVolumes3d<..., RefinedTriangles>): not ported.

**3. Slice 2 start (decoded the hit record, not ported).** @180408010 walks the grid's hit list (records of 0x50 bytes, next at
+0x48): +0 ia, +4 ib, +8 / +9 lower / upper valid (both set: the interval is subtracted; one only: re-queued or @1804092a0), +0xc
lower t, +0x10 .. +0x18 its normal, +0x1c upper t, +0x20 .. +0x28 its normal, +0x2c / +0x30 / +0x34 the lower's move id / sub-id /
byte, +0x38 / +0x3c the upper's; the cell (@1800d0700, un-shared) gets [lower, upper] removed by @1802f1e70 or @1802f11f0 (param_4)
with the ids packed (id x 4 + 4 + sub - 1); +0x124 counts. So DataModel 3's z field needs the kernels' upper surface too (DataModel 1
uses only the lower): next, gdb a flat end mill in Top (scratch mw46 c1/c1.case) at @18048a4a0 / @180408010, then @1802f1e70.

**Slice status (MW-DM3):**

| slice | status |
|---|---|
| map | 10.bm |
| 1 stock | cube, box mesh, **mesh import: ported, identical (21/21)**; cylinder slot 3 / revolved slot 0 (@1801c6ac0 / @1801c7b30): not started; GetMesh / Render of a dexel stock: not ported (the GL question settled: one path) |
| 2 3-axis cuts | the hit record and the subtraction's entry decoded (3. above); the kernels' upper surface, @1802f1e70 / @1802f11f0, the x / y fields: not decoded |
| 3 turning | not started |
| 4 app path | not started (mw_dexel.c has no caller in the app) |
| 5 per-part DM3 rows | none |

**Per-part table** (DataModel 1, unchanged from 10.bj: no app-path change; the app's mw_field.c rasterizer change is behaviour-neutral):

| part | moves | DLL volume | port volume | nails diff | maxdz | id diff |
|---|---|---|---|---|---|---|
| buckle-v12 | 17145 | 5201.23438 | 5201.23438 | 0 | 0 | 0 |
| BRACKET4 | 23081 | 10123.1074 | 10123.1074 | 0 | 0 | 0 |
| tramming-rod | 7821 | 41300.1211 | 41300.1211 | 0 | 0 | 0 |
| NAKTO-BRAKE-BRACKET | 15463 | 26998.0996 | 26998.0996 | 0 | 0 | 0 |
| PCR-RACK-56-9MM | 1734 | 446271.344 | 446271.344 | 0 | 0 | 0 |
| PCR-RACK-96-10MM-SOLID-ENGRAVED | 2199 | 324959.469 | 324959.469 | 0 | 0 | 0 |
| tien (lathe) and the other lathe parts | - | - | - | - | - | - |

DataModel 3 rows: none yet (Mastercam would run the PCR racks in DataModel 3 when their stock shape is 2, 10.bl; a lathe part always).

Scratch mw47: f1-f6.c / d650.c (the import), g1-g3.c (the GL check, its callers, the renderer ctor), h1.c (@180408010), m1/ (cx.stl,
the gdb files b*.gdb: breakpoints on the import / the slot-1 puts / the watchpoint that found the clip), r1/ r2/ (RENDER with
MWV_GL none / egl / egl-any, gd_*.txt the gpu flag), dxo/ (mw_dexel_oracle's last run), glgen.py (mwv_gl_fns.h's generator).

**Next (in order):** (a) slice 2: gdb the hit list for c1.case (flat end mill, Top, a cube), the kernels' upper t, @1802f1e70 /
@1802f11f0 (the interval subtraction with ids), port and add CUT cases to mw_dexel_oracle (DEXELS after VOLUME, the flush); then the
x / y fields' cuts (how @1801bbba0's chain reaches them), the other tools the DM1 port supports, the other tool planes; (b) the
dexel stock's GetMesh / Render (mwvExtFieldRenderManager, RefinedTriangles) - needed before the app can show a DataModel 3 stock;
(c) cylinder / revolved fills (slots 3 / 0); (d) turning; (e) slice 4 (FUN_180030940 in verify.c / cui_verify.c, the PCR racks'
stock shape, DAT_18005ff40, the lathe_verify.c hook) and slice 5.
