# Lathe Stock Setup: the page, the machine components behind it, their boundaries

The Stock Setup tab of Machine Group Properties for a lathe group (group +0x19e8 = 1) and the Machine Component Manager dialogs it opens.
Code: `viewer/lathe_comp.c/.h` (components, boundaries, edits; no UI), `viewer/mcam_lathecomp.inc` (the save, included by mcam_saveops.c),
`viewer/core_ui/cui_lstock.c` (page and dialog models, display, test steps), `viewer-qt/src/lcompdlg.cpp` (the dialog window; the page itself is
drawn by stockdlg.cpp from the table LST_859). Addresses: mastercam.dll for 0x1801f...., mclathe.dll for COMPONENTCLASS / LATHEPROJECTCLASS,
mcmachinedef.dll for the components and their dialogs. Replaces the choice LMG-6 (b) (no tab because it was not ported); a mill-turn group (6)
still has no Stock Setup tab.

## 1. The page (CGroupPg3Lathe, template 859)
Load FUN_1801f5d10, store FUN_1801f3570 (OnOK FUN_1801f4970, and first in every Properties...), enables FUN_1801f3970 / FUN_1801f3c40, All
FUN_1801f42f0, None 0x1801f4400, Shade FUN_1801f4710, the plane FUN_1801f5b90, the (Defined) texts FUN_1801f5fa0, after a delete FUN_1801f6400.

| Component | Properties | Delete |
|---|---|---|
| stock | FUN_1801f56e0 | FUN_1801f5870 |
| chuck jaws | FUN_1801f3f60 | FUN_1801f40e0 |
| tailstock center | FUN_1801f5950 | FUN_1801f5a70 |
| steady rest | FUN_1801f5530 | FUN_1801f5650 |

The sheet closes, by OK or Cancel: when a polygon changed (SetupComponentsChanged 0x1801e1960), SaveComponentsToDb + UpdateOpStock; the lathe
operations get new copies of the changed boundaries and are marked for regeneration. Cancel does not undo a component edited in the meantime.
Delete asks COMPONENTCLASS::OKToUnDefine 0x18000d9a0: a lathe misc operation that has the component's copy refuses.

## 2. The group record (op_group)
+0x8a8 stock plane (0x68), +0x1228 Fit screen, +0x1260 display on, +0x1264 shape, +0x16a8 Use Machine Tree, +0x16ac.. the six boundary ids (every 8
bytes), +0x16dc..+0x16e1 the six display flags, +0x16e2 Shade, +0x16e8 + 0x50 side the barstock block (with the margins, which no component has),
+0x1788 + 0x50 side the chuck block (MapToGroupChuck 0x180096b70), +0x1828 the tailstock block (MapToGroupTailstock 0x1800a66c0).

## 3. Boundaries
BOUNDARYCLASS polygon k = 2 slot (slots 0 / 1 left / right stock, 2 / 3 chuck, 4 tailstock, 5 steady rest), k + 1 its mirror, + 0x1b the unscaled
copies; MathScale 1000. Records: LBDRY_ID (ASSOC sub 10), `lmisc_lbdry_body`. InitColors 0x1800370a0 gives polygons 0..11 the scale (+0x10)
1000 and the others 1.0: our lb_init had left it 0.

- Stock, cylinder: MakeLatheCylinderTCABdrys 0x1800b6210 (the margins are added to the rectangle).
- Chuck jaws: ProfileFromParams 0x180096df0 (one rectangle, or three steps), moved by CalcRefPtVec 0x180093f00 for the clamping method (0..3 =
  OD #1..#4, 4..6 = ID #1..#3) and the grip radius, then MakeLatheTCABdrys 0x180096750 (right spindle mirrored, moved to the grip Z). A machine
  FromMCExtensions (record +0xf0) adds its chuck's own length (chuck GeoParams +0x20).
- From stock: CalcJawPos 0x180093a80 (`lc_jaw_pos`).
- Tailstock center: MakeParametricLatheTCABdrys 0x1800a64c0; From Stock CalcAxisPosFromStock 0x1800a4920.

## 4. Component parameters (ASSOC 12, 0xa10 bytes)
Common: +0 name, +0x7c type, +0x80 colour, +0x88 RefPt, +0xb8 InitPt, +0xd0 InitXform, +0x178 chord tolerance, +0x218 uid, +0x230 own / next /
previous / child / machine, +0x248 geometry type.

| Component | Fields |
|---|---|
| stock (1, geometry 4) | +0x250 radius, +0x258 length, +0x260 axis, +0x278 base, +0x290 inner radius, +0x4a0 master stock |
| jaws (0x6b, geometry 1) | +0x518 grip length, +0x520 Z, +0x528 radius, +0x530 method, +0x532 From stock, +0x533 Grip on maximum diameter, +0x538 width, +0x540 height, +0x548 width step, +0x550 height step, +0x558 chain, +0x560 thickness |
| center (0x192, geometry 1) | +0x4a0 point Z, +0x4a8 diameter, +0x4b0 point angle, +0x4b8 length |

Defaults of a new one (InitDflts without a .prm file; none is installed), inch / metric: stock radius 1 / 25, length 4 / 100; jaws 1.5 x 2,
steps 0.25 / 0.5, thickness 0.625 / 37 x 50, 6 / 12.5, 15; center 1.25 / 30 diameter and length, 60 degrees. Then the session's last values.

## 5. Where a component goes
Stock: MakeBarstock 0x18000ca20, under the jaws of the side's first chuck, else under the chuck. Jaws: MakeChuck 0x18000ccd0, under the chuck,
over the stock it already holds (AddToTree 0x180087920). Center: MakeTailstock 0x18000d0e0, under the first tailstock.
Machine position (InitPt X): GetMastercam2MachineVector 0x18007f6e0 + AdjustComponentsInitPtX 0x180093300 (jaws) / 0x1800a4550 (center): the
jaws' back edge meets the chuck, the other components move with it.

## 6. Use by the operations
A stock edit gives the group's operations new copies with the valid byte 0, as Mastercam: until they are regenerated a new Face finds no stock
(GetComponentsFromDb 0x18010d120 invalidates the polygons) and "Use stock" is grey. A home move over the center: GetVirtualPoint 0x1801dcd20, ported
with this page (lathe_rapid.c); no stored part with a center was at hand to check it against.

## 7. Display
COMPONENTCLASS::Draw 0x18000c0d0: each entity of the unscaled polygon and its mirror, colours 103 stock, 109 chuck, 178 tailstock, 40 steady rest.
Shade boundaries (group +0x16e2, FillBdry 0x180033000): MakeDisplayList 0x180038570 fills each polygon in the line's colour, unlit, and draws the outline in style 1.
The end points Mastercam also draws (GL_POINTS) are left out.

## 8. Ours, or not decoded
- The uid of a new component: from a counter (Mastercam: GenerateUUID), so that a saved part is reproducible.
- Cancel of a component dialog puts the drawn boundary back; where Mastercam does that was not found.
- Preview Lathe Boundaries: the prompt text "Press Esc to return to the dialog".
- The two prompts of the jaws' Make from 2 points (get_rect_corners) are not decoded: none is shown.
- Old LBDRY records of a deleted component are dropped at the save; Mastercam leaves them.
- Body byte +0x8c of an LBDRY record: lathe.mcam_8 (X8) has 2, the 2017 parts 0; what writes it was not found. Ours is 0.
- Not ported, refused with a message: other stock geometry (block, solid, extrude, revolve), jaws from a chain, From Machine, the steady rest's
  dialog, picks with a stock plane other than Top, the colour picker and translucency, Use Machine Tree.

## 9. Tests
`tools/tests/lathe_stock_test.sh`: the boundaries of three stored parts (lathe.mcam_8, millturn.mcam_8, TUTORIAL #1 TURNING TOOLPATHS.mcam) from their
components' parameters, and a new part written and read back (.mcam and project). op scenes `lstock_*` (our own results, no Mastercam reference).
