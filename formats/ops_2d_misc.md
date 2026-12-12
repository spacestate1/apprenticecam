# 2D Toolpaths gallery: Manual Entry, Point, Start Hole, Auto Drill (2026-12-11, branch ops-2d)

Sources: decomp/mcmill_all.c (mcmill.dll), decomp/b11/core_b11.c (mccore.dll); dialogs: mcmillres.dll / opmanres.dll templates (tools/pe_dialogs.py).
op +X = record 0x68 + X. Stored samples: **none** - the corpus holds opcode 17 / 19 only as the defaults library's records (Mill_Inch.mcam-defaults op 10,
Mill_MM op 12), so nothing here is checked against a Mastercam NCI. Scenes: tools/tests/ops2d_scenes.txt.

## 1. Manual Entry (opcode 0x11)
manual_entry_assoc @18019b450 (l.285044): init_operation(0x11), edit_operation (dialog CManEntry, mcmillres 716, titled "Manual Entry"), bnci_section;
a Cancel of a new op and a failed generation ask keepOp() ("Do you wish to keep this operation?", caption "2D Toolpaths"; No deletes it).

| record | op | |
|---|---|---|
| 0x6e (0x78) | +6 | comment: zeroed at OK; "UNDEFINED" (2634) with an empty text |
| 0xa21 (0x104) | +0x9b9 | the text file's name |
| 0xb28 / 0x151c i32 | +0xac0 / +0x14b4 | the file's time / size (0 without it), FUN_180199610 |
| 0x1228 (0x2ef) | +0x11c0 | the text, CR LF lines, at most 0x2ed characters |
| 0x1518 i16 | +0x14b0 | 0 typed, 1 a file |
| 0x151a i16 | +0x14b2 | 1 = read only when posting |
| 0x1520 i16 | +0x14b8 | NCI gcode 0x3ed (1005, comment) / anything else in the dialog = code; 0x3ee (1006) written |

Dialog: init FUN_180199f10 l.284171, enables FUN_180199920 / FUN_18019a750, OK FUN_18019a2d0 l.284326, Select l.284480. Edit now / Edit a copy
(edit_filename, Mastercam's editor) are greyed: NOT PORTED. The Data stream combo is hidden (one stream).
Generation (bnci_manual_entry, l.284762; cam2d.c gen_manual): no section start; one bnci_wr_1005(gcode, line) per line - fgets 299, trailing then leading white
space taken off; only the name with "read only when posting". Post: FUN_180083130 reads the file again (viewer/mp/nci_ascii.c); a file that cannot be read is
refused (ours: the post stops with a message). Our LinuxCNC post refuses a Manual Entry op with a visible message (its meaning there is the user's decision).
Code: cam2d.c cam_manual_record / gen_manual, core_ui/cui_manual.c, viewer-qt manualdlg.cpp, nci_write.c nciw_manual_section, mcam_saveops.c.
Saved .mcam (2026-12-11): Manual Entry and Point sections are written (mcam_saveops.c). NS-1's gate is about where an engine starts a new section-start block;
here the decompile settles it: Manual Entry none, Point one, at its first point. tools/tests/nci_save_check.py: both open clean. No stored Mastercam section to compare with.

## 2. Point (opcode 0x13)
point_toolpath_dialog @1801a2200 -> mccore misc_ncpoint @1805b2400 (core_b11.c l.8644) -> ncpoint @1801a7ff0 (l.294794): run_tp_pt_bar (l.295205) with the
Point Toolpath dialog (opmanres 25612, mastercam.dll DisplayPointToolpathDialog @180418f00): move type Rapid (the start's) / Feed, Backup, OK with at least one
point; then edit_operation (RunPointBasedTpDialog: the pages of FUN_18026f760, no Cut Parameters and no Linking Parameters for 0x13), bnci_section.
A pick (FUN_1801a7dd0, l.294700): the AutoCursor point; a point entity is made when the pick is on no entity; TP kind 1 record 'P' (+0xb0), +0xd8 = the mode 0 / 1.
FUN_1801a8ed0: op +0x88 = op +0xd4 = the point count.
Generation bnci_point_toolpath @1801a6d90 (l.294030): the points in op coordinates, gcode = the mode, feed op +0x310, contour flag 1 on the first feed
move, |2 on the last point; one section start at the first point. **There is no clearance / retract move: the first rapid goes straight to the first point.**
NOT PORTED (refused or greyed): a point with text (TP +0x163; FUN_1801a9010 / FUN_1801a8fa0), the dialog's Edit Point group (edit mode 'A' 'D' 'M' 'C').

## 3. Start Hole (NOT PORTED) and Auto Drill (PORTED, 3.2)
Start Hole: start_hole_dialog @180094040 (l.99270), dialog 732 (FUN_180091ec0). FUN_1800936c0 (l.98816) on the chosen ops: bnci_create_zfeed_arcs(ids, n, 4, 2,
extra diameter, extra depth) makes blanked full arcs at the ops' plunge points, group "Start holes" (string 0x9ec), init_operation(2), then **Auto Drill's own page
object**: FUN_180092fa0 -> FUN_180092ca0 (the selected arcs as 'C' points), FUN_18000d2a0 (run without the dialog = Basic) or DoModal (Advanced); the drills are moved before
the first chosen op. So Start Hole needs Auto Drill's kernel.
Auto Drill: pro_drill @180090fa0 (l.97015); dialog object FUN_1800900e0; kernel FUN_18000d2a0 (l.10919): FUN_180018190 (read the pages), FUN_18000bcd0 / FUN_18000c6f0,
FUN_180014aa0 (the point list by diameter; 0x9e9 = no points), FUN_180016890 (spot drill op), FUN_180013370 (pre-drill ops), FUN_18000f6d0 (the finish drills; tool picked
from the library or made), FUN_18000d040 (chamfer), reorder_operations, FUN_180015db0, bnci_regenerate_ops; each op written by FUN_18000d0f0. The options block is
DAT_1804fd080 (0x2c0 bytes). Next functions to read: bnci_create_zfeed_arcs (mccore, not decompiled), FUN_180014aa0, FUN_18000f6d0.


### 3.1 Auto Drill decode (2026-12-11; read from decomp/mcmill_all.c and mcmill.dll's code; the port: 3.2)
- Entry pro_drill @180090fa0 -> FUN_180090b10(0): property sheet FUN_1800900e0 - pages 543 Operation Type, 545 Settings, 398 Custom Drill Cycle Parameters,
  548 Pre-drilling. init_operation(2) makes a temporary op, tp_pt_mgr(op, 0x10) is the Drill Point Selection, then the sheet; the temporary op is deleted.
- Points FUN_18000dfd0: the temporary op's TP kind 1 'C' / 'P' records whose entity is an arc (full: |sweep| - 2 pi <= 1 degree), or a point with "Create arcs on
  selected points" (DAT_1804fd306, dia fd308 >= tol; else warning 0x9ea / 2538); none -> 0x9e9 / 2537. Then FUN_180010f20, FUN_180012ae0 (pre-drill list),
  FUN_1800159a0 (ascending radius, selection sort), FUN_1800142f0 (concentric filter; without arc views also drops the points of another view), FUN_18000bb70.
- Point record 0x350: +0x30 / +0x38 / +0x40 centre, +0x48 radius, +0x58 sweep, +0x60 view, +0x70 eptr, +0x7a used, +0x80 / +0x88 max / min z of concentric arcs of
  one radius, +0x90 group, +0x98 dia, +0xa0 tool type, +0xa8 thread, +0xb8 solid.
- Options (defaults l.15270-15350; inch | metric): fd080 finish tool index 0, into the table @1804367b8 of {type, ?, string}: 3 Drill, 4 Tap RH (coarse, fine),
  5 Tap LH (coarse, fine), 6 Reamer, 7 Bore, 10 End Mill, 2 Spot Drill (index 8 = spot only); fd082 match arc 0; fd083 suppress the closest-tool question 0;
  fd084 spot 1; fd088 maximum tool depth -0.25 | -6; fd090 spot dia 0.5 | 10; fd098 chamfer 0 none / 1 with the spot / 2 own op; fd0a0 chamfer 0.03 | 0.8; fd0ad tool
  library; fd1b2 pre-drill 1; fd1b8 minimum 0.375 | 9.5; fd1c0 increment 0.375 | 9.5; fd1c8 stock per side 0.04 | 1.0 (check fd1e0 = 0); fd1d0 / fd1d8 pre-drill tip
  comp / breakthrough 0; fd2e8 diameter tolerance 0.0006 (x 25.4); fd2f0 / fd2f8 finish tip comp / breakthrough 0; fd300 5 axis 0; fd302 sort / group 0; fd305 arc views
  0. Kept in the AutoDril .prm (FUN_180013d00 / FUN_180018190). Op +0x1202 sort = 0x11.
- Tool search FUN_180017830(type, dia, thread, mode): part tools then the library with |D - d| <= fd2e8 + 1e-6; mode -1 = the entry before the first D >= d (so
  the closest smaller; none when the library has no D >= d). FUN_1800104b0: exact, then mode -1; a smaller one is asked ("0x9da tool. 0x9db closest ?", fd083 skips).
- Pre-drill list FUN_180012ae0 (l.14595-14740), per point: d = 2 (r - tol), or 2 (r - fd1c8) with fd1e0; diameters fd1b8 + k fd1c0 while <= d, then (d < cur) the
  last one; tap types take the tap drill diameter FUN_180010860 (tables DAT_180435ed0 / DAT_1804363e0).
- Order of FUN_18000d2a0: FUN_180016890(0) spot, FUN_180013370 pre-drills (one op per diameter), FUN_18000f6d0 finish (one op per diameter), FUN_18000d040 chamfer
  (fd098 = 2 -> FUN_180016890(1)), reorder_operations, FUN_180015db0 (fd302), ops without points deleted, bnci_regenerate_ops.
- Spot FUN_180016890: tool type 2 of fd090; D = 2r (+ 2 fd0a0 for a chamfer); D above the tool's: skipped (chamfer op) or warned once 0x9de / 2526 and D = 2r; depth
  = -|tool_tip_length(D, tool tip angle)|, not below fd088 unless chamfering; the op's depth is the first point's, every other point gets its own depth, TP +0xe0.
  That own depth is ported (Hole.dep; tools/tests/point_depth_test.sh).
- Pre-drill / finish ops: op +0x1200 / +0x11f8 from the two tip comp pairs; the TP's z is overwritten with op depth - tip length (FUN_18000cf70, 0x18000fbd8). The
  regeneration then takes it from the entity again: mccore FUN_1801047d0 -> tp_update_ent @180038ee0 writes +0x98..+0xa8 with tp_calc_pt (decomp/xformop/
  xform_assoc.c l.25192-25200, l.26780-26784), when its +0x10 is set (BNCISection
  ctor FUN_180102420 l.7418 = bnci_section's second argument, 1 from bnci_regenerate, decomp/dirty/core_regen.c l.856) and the op has points. So the written z
  does not reach the NC and the op drills as any drill op: incremental depth / top (Mastercam's default drill op) from the arc's z. Read, not run in the DLL.
- Start Hole's bnci_create_zfeed_arcs is mccore RVA 0x1303f0 (not decompiled).

### 3.2 Auto Drill port (2026-12-11, branch ops-2d)
Kernel viewer/auto_drill.c (pure C), flow and state viewer/core_ui/cui_autodrill.c, sheet viewer-qt/src/autodrilldlg.cpp (four tabs), gallery item "Auto Drill" of
the 2D galleries (mainwindow.cpp). Drill Point Selection first; OK makes one Drill op per tool, computed as the Drill dialog's OK does: template heights, comment, sort
17, tip comp / breakthrough, custom parameters (record 0x12c0 / 0x1270..0x12b8) copied as FUN_1800100b0 copies them; the tool as init_op_tool_info (open_params'
op_force_tool).
- Also decoded for it: FUN_180010f20 (l.13463) and FUN_18000bb70 (l.9573) write only +0x80 / +0x88 of a point (the z range of concentric arcs, the pre-drill's lowest
  z); nothing on the arc path reads them, so they are not ported. FUN_180015db0 (l.16803) acts only with fd302 (sort / group by plane). Page 398: the ten parameters and
  "Apply custom drill parameters". FUN_180010860: inch table 52 rows, metric 40 (in auto_drill.c; inch coarse = the first row of a diameter, fine the second; metric the
  first), then a tap of that diameter in the part / library (pilot +0x288, thread +0x18), then the tap's root diameter +0x408 when set. Not ported there:
  TlToolLibraryX::UpdateTool (Mastercam writes the tap drill into the library's tap when its root diameter is 0). FUN_18000d920 splits the finish diameters by any
  difference, FUN_180013100 the pre-drills by tol. The concentric filter keeps every point when it would drop all (l.15632), and always the higher pre-drill arc
  (l.15770). mccore reorder_operations 0x1800cb520 puts the new ops in the order of the id list, i.e. the order they were made.
- Check: tools/tests/auto_drill_oracle.sh (tools/peloader --autodrill, mcmill_ad.c): mcmill.dll's own pre-drill list, sort, concentric filter, tap drill, tool search
  and diameters against auto_drill.c on random lists, 3 seeds x 2000 cases: 0 differences; red with MUTATE=1 and with the filter's <= / < swapped. Scenes
  tools/tests/ad_scenes.txt (OP_SCENES=...): spot / pre-drill / finish / chamfer / tap / points / save .mcamui and .mcam, reopen, regenerate, post - the LinuxCNC program
  after .mcamui or .mcam + regenerate is the same as before.
- **Not checked against Mastercam**: no part with a stored Auto Drill NCI is known, so the operations themselves (spot depths, op order, per-op settings) are read
  from the decompile only. The plain Drill feed is whatever the Drill op has. (The closest-tool picker FUN_1800104b0 is checked since 2026-12-11, 3.4.)
- Greyed, with a tooltip: Use arc views, 5 axis, Sort / Group by plane, Select default spot drill, the library's Select..., Home pos / Ref point / Rotary axis / Planes /
  Misc values, the heights' "..." picks. Points on solid edges (no arc entity) are left out (Mastercam leaves kind 27 points out of this list too); arcs on points only
  in the Top plane (else a message). Ours: the sheet drawn 25% wider. (The session-only options, our coarse / fine words and our Tip comp prompt: replaced 3.4.)
- Existing gap seen: a .mcamui project does not keep a Drill op's sort number (no effect on the toolpath; the .mcam save does).

### 3.3 Start Hole decode (2026-12-11; NOT PORTED, greyed)
bnci_create_zfeed_arcs @1801303f0 (mccore; args ids, n, colour-mask selection 4, depth mode 2, extra diameter, extra depth); per mill / router op with +0x94 = 0 (not dirty):
1. Walks the op's NCI lines (0x370 each): 1000..1002 = tool change (opcode from 1016, view from 1014, origin 1013, diameter from 20004 else op +0x2e8), 1016 = new opcode /
   pass; 1040..1041 skipped; drill opcodes skipped. FUN_18013a970 = a feed line (gcode 0 / 1) with the same X / Y (< tol) as the previous motion line (FUN_1801327c0:
   the last line before it whose gcode is not 1005..1008, 1026 or 1055 (FUN_18013a8a0) and, with its flag, is a motion: 0-3, 11, 20-23, 30-33, 81-83, 100 (FUN_18013a8d0)), i.e. a plunge (z below the previous) is told by its third out value; gcode 100 too.
2. A gcode 1 plunge with +0x24 clear makes a record (0x88 bytes): [0..2] the point (op coordinates), [3..5] world (op_to_wpt), [6..8] the previous point (the feed
   start), [9..11] the clearance point, [12..14] retract, [15] radius = tool dia / 2 + extra diameter, +0x80 view.
3. Pass 2: a record whose [14] (retract z) is set gets a second record at that z (+0x85 = 1) unless another record of that place, view and radius is as high.
4. Pass 3, pairs of one place / view / radius: mode 0 keeps the lower, 1 the higher, 2 keeps both ends: the lowest (z += extra depth unless +0x85) and the highest
   (+0x84 = 1: its z raised to [8]), those between deleted (+0x82).
5. Each one left: store_ent of a full arc (radius [15], view) with +0x40 / +0x4c floats [11] and [14] (the arc's z range for the drill).
Then FUN_1800936c0 (l.98816): group "Start holes" (0x9ec) made or made active, init_operation(2, no defaults), comment / NC name, FUN_180092ca0 (selected colour-4
full arcs as 'C' points, blanked), Auto Drill's kernel (Basic: FUN_18000d2a0 with no sheet; Advanced: the sheet).
**Read further 2026-12-11 (decomp/mcmill_all.c; not ported yet):**
- start_hole_dialog l.99270: product bits / machine type 1-3 / product_level_ok(4); FUN_180093540 first: if any Drill op has op +0x129a ("made by Start Hole",
  set from sheet +0x2f04 in FUN_18000d0f0 l.10892) the question 2541 "Delete ALL existing start hole drilling operations?" (Yes: all of them deleted); then the dialog
  only when some op is neither a drill nor a no-NCI op, else warning 2542 "No milling operations exist that can produce drilling start holes".
- Dialog 732 "Drill start holes" (CDrlStart, FUN_180091ec0 l.97824 / init FUN_180092680 l.98065): tree 1985 = COpMgrTree of the groups and ops without the drill and
  no-NCI ops (FUN_180092500); Additional diameter 2112 = 0, Additional depth 1068 = 0, Basic (2109, default) / Advanced (2110); Tool library + Select... (get_filename,
  tool_suffix) shown by its file name (FUN_180092ab0); Diameter match tolerance 2042 = DAT_1804fd2e8 after reading AutoDril.prm (ctor: FUN_180013d50 on a fresh
  sheet); Comment 25126 (0x77 chars, the new op's comment); "To batch" 25601 (greyed in SolidWorks). Advanced greys the comment, tolerance and library (FUN_180092390).
  Title FUN_180092b60: "%s - %s - %s" of 2540 "Drill Start Holes", the post's name (PostProcFile) and cur_op +0x170.
- OK FUN_180092790 l.98095: the tree's selected ops (GetSelectedOperations), FUN_1800936c0(ids, n, extra diameter / 2, extra depth, comment, lib?, to batch, library,
  tol, Advanced). There: list_op_restore_bnci, FUN_180093540 again, bnci_create_zfeed_arcs(ids, n, 4, 2, extra radius, extra depth); arcs made: the group "Start holes"
  found by name, else list_grp_add_empty under the active group (else the machine group), set as the default operation group; init_operation(2) with the comment,
  +0x170 = the "lib?" string, +0x291 = to batch; FUN_180013d50 (AutoDril.prm); then these options overwrite the block: 5 axis 0, finish breakthrough 0, chamfer 0 /
  size 0, heights (clearance on, incremental off, 2 in / 20 mm only when Basic; feed plane incremental; depth 0 incremental; top 0 incremental; retract off), arc
  diameter 0, From top arc 0, suppress prompts 1, group = Start holes; Basic also: spot off, pre-drill off, tolerance and library from the dialog; finish = Drill,
  arc views 1, sort 1; written (FUN_180018190), then FUN_180092fa0(block, op, Advanced, 1) l.98376: a temporary Drill op, FUN_180092ca0 (the arcs as points),
  the .prm written again and read, the op's heights from the block, sort global DAT_1804f1810 = 0x11, sheet +0x17094 = 0x101; Basic: FUN_18000d2a0, Advanced: the
  sheet (DoModal); the temporary op deleted. Back in FUN_1800936c0: the Start holes group, when it was made now and holds no op, is deleted and then (only then) the
  ops with an id >= the template's are moved before the first chosen op (list_op_move; disassembly 0x180093d1e-0x180093d9e checked: r14b = 0 when the group was there
  before or holds an op). So in the usual run the new drills stay in the Start holes group and are **not** moved (correcting 3.3 above). The non-associative selected
  colour-4 arcs are deleted, the colour-4 selection cleared, the default group restored.

### 3.4 Auto Drill cleanups (2026-12-11, branch ops-2d)
- **Finish tool list** = FUN_1800150c0 l.16205-16236 (CB_ADDSTRING): mcmillres 2302 Drill, 2310 Tap RH Coarse, 2311 Tap RH Fine, 2312 Tap LH Coarse, 2313 Tap LH Fine,
  2305 Reamer, 2309 Boring Bar, 2308 End Mill - Flat: eight entries (index 8, spot only, is not in Mastercam's list; the kernel keeps it for a .prm value).
- **AutoDril.prm**: FUN_180013d00 l.15253 build_filename_s("AutoDril", prm_prefix, prm_suffix) (mccore strings "COMMON\\PRM\\", ".prm"); here AutoDril.prm in the
  configuration folder (MCAMUI_PRB_DIR for tests, as rg_prb). The file is the 0x28d0-byte global DAT_1804fbec0 itself: FUN_180013d50 l.15269 (each sheet start,
  l.14046) zeroes it, sets the defaults (l.15290-15345), fread's the file over it; FUN_180018190 l.18432 (first call of the run, l.10953) fwrite's it. Offsets in the
  file: 0x11c0 i16 finish, 0x11c2 match arc, 0x11c3 suppress prompts, 0x11c4 spot, 0x11c8 / 0x11d0 spot max depth / dia, 0x11d8 i16 chamfer, 0x11e0 chamfer size,
  0x11e8 i32 group, 0x11ec From top arc (written; the run's own op +0x11ec is the temporary op's, not the file's), 0x11ed library [0x105], 0x12f2 pre-drill, 0x12f8 /
  0x1300 / 0x1308 minimum / increment / stock, 0x1310 / 0x1318 pre tip comp / breakthrough, 0x1320 stock on, 0x1321 the file's own name [0x104], 0x1428 diameter tol,
  0x1430 / 0x1438 finish tip comp / breakthrough, 0x1440 5 axis, 0x1442 i16 sort, 0x1445 arc views, 0x1446 / 0x1448 arcs on points / diameter, 0x1520 "independent
  of the solid", 0x1521 + 0x1528.. custom parameters on + 10 values (read back into the sheet for a Drill op, l.15395-15430); the temporary op's heights at their op
  offsets (0x108 / 0x110 / 0x111 clearance, 0x118 / 0x120 and 0x128 / 0x130 the drill retract, 0x121 = 0, 0x138 / 0x140 depth, 0x280 / 0x288 top; l.18509-18521),
  read only by Start Hole (l.98623). Bytes not known here keep the file's. Check: scene ad_prm (a second Auto Drill opens with the first one's options; red with
  the increment read from 0x1308).
- **Create arcs on selected points**: default diameter 1.0 in both units (DAT_1804fd308, l.15325); the edit is live for a new Auto Drill (sheet +0x2ec0 = 1, l.9000,
  l.11345); a diameter <= tol turns it off (l.14073-14083). (Was: 0 and greyed without picked points.)
- **Tip comp...** = CDrillTip, mcmillres dialog 184 "Drill tip compensation" (FUN_18008fb10; opened by FUN_180019d00 l.19360 and FUN_18001a950 l.19814 with
  mode +0x4e28 = 0): Tool diameter / Tip length / Tip angle 0, Tip angle greyed (FUN_18008fe80), the breakthrough in / out; a diameter typed recomputes the tip
  length (tool_tip_length). Its picture: mcmillres bitmap 0x9f from the icon pack (absent: an empty frame).
- **Closest-tool picker** FUN_1800104b0 l.12993 now runs from mcmill.dll in tools/tests/auto_drill_oracle.sh (no stand-in): exact, else closest smaller
  (FUN_180017830 with add = 1), the not-found box (caption 2521, "%s\\n%s\\n%s\\n\\n" desc / 2524 / library + 2517) and the Yes / No question
  ("%s %s.  %s %s ?" 2522 / desc / 2523 / closest; No = no tool), both silent in the hidden "Library creation mode" (sheet +0x2ec4, Ctrl+Shift: not ported). The
  tool text FUN_1800175d0 l.17725: "%.4lf <type>" / "%.4lf-%hd <type>" / "%.4lf-%.2lf <type>", MakeUpper (mfc #8263), then mccore **pack_string** (0x1806f2e00,
  read from its disassembly): a place-holder (first of "~!@#$%^&*()_+-={}[]|:;'<>,.?/`" not in the text) marks a first space, trailing blanks, the 2nd.. spaces of
  a run and the trailing zeros of a '.' followed only by digits up to a space / end; the place-holders are removed ("0.1250 SPOT DRILL" -> "0.125 SPOT DRILL",
  "10.0000 DRILL" -> "10. DRILL"). Result 3 seeds x 2000 cases: pick 36,000 queries (about 22,600 prompts), 0 different; red with MUTATE=1 and with the zero
  stripping turned off. In the oracle: the CStrings run on mcce_rt.c's CString plus LoadString / Format / MakeUpper / operator= of mcmill_ad.c; init_tl_ent gives
  the next number, store_ent_assoc fails (FUN_18000bcd0 not reached); mccore's strchr / _mbsnbcpy_s / isdigit IAT slots and its MCCoreRes handle (0x1804d61f0)
  patched.

## 4. Check surfaces on the classic 3D ops (NOT PORTED, refused with a message)
All 1,861 sample parts scanned (cam_cli PART tprefs, TP kind 4 flag 4): only 5-axis ops (45, 46, 110) hold check surfaces; no 3-axis classic op does, so
there is no NCI to check a port with. mcmsurf FUN_180290fb0 (mcmsurf decompile l.428828, per surface l.429259-429310) uses them as further surfaces of
the same drop model, with their own radius / stock. Still to read: the other uses of DAT_1805034a1 (l.197351, 202010, 210468, 310166, 318164-318263, 336878,
426823, 436313, 436731, 493156).
