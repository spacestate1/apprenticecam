# Display and backplot of the stored multiaxis NCI (g 11 records) (branch mx-display, 2026-12-02)

User decisions M-3 (toolpath + backplot, no 4 / 5-axis post) and M-5 (display the stored g 11 records before any regeneration) -
formats/user_decisions.md. The g 11 record layout: formats/mx_rotary4.md 4.1 (bnci_wr_5ax @180090f40: +0x18 tip, +0x30 tool-axis
point, +0x48 feed (-2.0 = rapid), +0x50 code, +0x52 kind, +0x58 unit axis).

**Result.** Opened parts now show the stored path of every multiaxis op (2017 / X9 parts): a polyline through the tool tips in the
toolpath rapid / feed colours, as Mastercam's toolpath display draws it (section 2). Backplot plays the tips and, with "Display
vectors" (19019) on, draws each move's tool vector (section 3). The post refuses a multiaxis op (M-3). Checked on 283 corpus ops /
1,299,497 records (section 5). Not done: the tool's tilt in Backplot, rotary-axis wrapping (section 9).

**Branch nci-display-fix (2026-12-02)**: 2018 parts' NCI is read in the 2017 layout (section 6); every motion record (G0-G3, 81, not only
g 11) goes through the op's tool plane as plot_bnci does, lathe ops included (section 7); identity planes are unchanged (section 8).

**Branch nci-display-fix2 (2026-12-02)**: Top (identity) planes follow the same plot_bnci rules as every plane - plane-2 arcs, no line
from the tool change, drill points as plot_drill_move_wcs (section 8, ND-1..3 resolved by the Mastercam-default rule); the rotary axis
of the tool change (section 10: the user's millturn.mcam_8 C-axis ops draw again, placed as Mastercam's own setup sheet shows them);
the 2018 OP_ID record layout (section 11); the other stored-NCI readers on 2018 parts (section 12).

Sources: **core** = `~/mastercam-re/work/mxd/core_draw.c` (mccore.dll, DumpDecomp of draw_bnci / draw_bnci_lin / draw_to_3d_pt /
fiveax_caxis_simulate, depth 2); **mc** = `~/mastercam-re/work/mxd/mc_plot.c`, `mc_plotwcs.c` (mastercam.dll init_plot_vars /
plot_to_3d_pt / set_bp_pos / plot_to_3d_pt_wcs); **bpb** = `~/mastercam-re/work/mxd/e11.c` (backplotbnci.dll, the E_nci_mill_11
vtable 67e42320, `vt11.txt`); `refs_cf48.txt`, `refs_vec.txt` (RefsTo). Dumps are outside git (as the other modules' dumps).

## 1. Where Mastercam draws the stored NCI

`draw_bnci(op, ..)` @18009e1e0 (core l.9) reads each op's records (`bnci_read_from_disk`) and, unless GAF toolpaths are used
(`UseGAFToolpaths`, a mastercam.dll bool), calls **`plot_bnci(rec, colour, draw_tool)`** @1805c8fb0 for the motion codes
0 1 2 3 **0xb** 0x51 0x53 100 200 0xc9 (core l.505-525). The GAF branch (FUN_1800a3430 @1800a3430, case 0xb core l.2438-2451) does the
same thing in its own renderer: `GrToolpath::LineTo(tip world, feed, rapid = feed == -2.0)` with colour 1 = tp_rapid_color, 0 =
tp_linear_color (core l.370-410). Which branch runs is the mastercam.dll bool; both give one line per record to the tip.

## 2. The toolpath display of a g 11 record (ported: mcam_load.c `nci()`)

- **Colour**: draw_bnci picks `tp_linear_color` for code 0xb (`bVar9 = iVar40 == 0xb` -> LAB_18009ecb0, core l.457-472; code 0 gets
  tp_rapid_color). plot_bnci case 0xb (core l.2969-3030; 0xe l.2985, tree +0x75a0 l.2993): colour = literal 0xe when the feed +0x48 == **-2.0**, else the caller's
  (linear) colour; `GetHardcopyColor`; 0xe with the Operations Manager present -> `tp_rapid_color` when tree +0x75a0 != 0 (the
  "display rapids" state draw_bnci also reads as `local_a44`), else `gr_back_color` (rapids not shown). Ported as the 3-axis rule:
  feed == -2.0 -> a K_RAPID polyline (config 5046, hidden with show_rapid off), else K_CUT (config 5045).
- **Point**: `plot_to_3d_pt(1, tip + origin)` when `DAT_18142cf48 == 0`, else the tool-axis point +0x30. DAT_18142cf48 has only
  reads (refs_cf48.txt: plot_bnci 1805c93dc / 1805c943f) and lies past the raw end of mccore's .data (va 0x12ab000 + raw 0xc6c00 =
  0x1371c00 < 0x142cf48: .bss) -> always 0: **the tip is drawn, the tool-axis point is not**. No tool-axis vectors in the graphics
  window (they are a Backplot option, section 3).
- **The line**: plot_to_3d_pt -> plot_to_3d_pt_wcs @18044cd20 (mc_plotwcs.c): `view_to_world(p, bp_nci_view)`, a line from
  `plot_prev_3d_pt` to it (drw_3d_line, or draw_wrapped_line_wcs / draw_rotary_line_wcs on a rotary axis), then prev = the point,
  valid = 1. init_plot_vars @18044ab50 (mc_plot.c) clears `plot_prev_pt_valid`: draw_bnci calls it at a 1002 tool change (case
  0x3ea, core l.540-566). So the first g 11 after a tool change only sets the position (no line from the tool change's +0x50).
  set_bp_pos @18044d460 then stores the world tip as prev (core l.3005).
- **The tool plane**: plot_bnci case 0x3f5 (1013, core l.3224-3268; a view change also calls init_plot_vars, l.3250-3252): bp_nci_view = +0x32 when < 9 else bp_scratch_view; bp_t_origin
  = +0x38 / +0x40 / +0x48, bp_origin_on = a component's |value| > tol; case 0x3f6 (1014, l.3269-3301): when bp_nci_view > 8 the
  scratch view's matrix = +0x18 .. +0x5f, then LeftHandView (records the handedness only). The tip + origin (when on) goes through
  view_to_world (rows = view axes; views < 2 identity). Ported in `mcam_nci_view_rec` / `mcam_nci_view_to_world` (mcam_load.c);
  ours: the origin is always added (one within tol moves a point by less than tol). **Measured**: the first record's world tip = the
  tool change's +0x50 in SWARF OUTPUT FORMAT 4 AXIS HORIZONTAL (view 2) and LIMITS (X9, views 5 and 19 with its 1014 matrix).
  Corpus (2017 + X9 g 11 ops): views 1 (264 ops), 5, 2, 19; every origin 0.
- **Rotary axis**: plot_to_3d_pt (mc_plot.c l.229-283) wraps a g 11 line (draw_wrapped_line) when bp_simul_rot != 0 and
  bp_rot_axis' type is 1 (section 10); bp_simul_rot's value is NOT DECODED, so a g 11 record under type 1 is **left out** (counted in
  McamFile.n5ax_left); types 0 / 2 / 3 draw the plain line (branch nci-display-fix2; before, every +0x80 != 0 was left out). Every
  corpus g 11 op has +0x80 = 0.
- **Not ported**: draw_bnci's 1002 case does **not** call init_plot_vars when the tool number and `local_9f0` (1016 +0x5c) equal the
  previous op's and no -8 record was seen (core l.547-553): the path then continues from the previous op's last point. Here every
  op starts afresh (its line would belong to the next op in the Operations Manager's grouping). The 3-axis records (g 0 / 1 / 2 / 3 /
  81 / 100) go through view_to_world(bp_nci_view) as plot_to_3d_pt_wcs takes them: section 7 (branch nci-display-fix: non-identity
  planes; nci-display-fix2: every plane, section 8).
- Counters: Op.n5ax (g 11 records of the op), McamFile.n5ax / n5ax_left, nmoves counts them.

## 3. Backplot (ported: nc_post.c stored_events / nc_motions, core_ui cui_backplot.c)

- backplotbnci's **E_nci_mill_11** (vtable 67e42320, bpb): the entity is the record from +0x10 on (clone FUN_67dc4460: +0x10 tip,
  +0x28 axis point, +0x40 feed, +0x48 / +0x4a code / kind, +0x50 unit, +0x68 byte). Its draw slot FUN_67dc4fc0 emits a `RapidFlag`
  when **feed < -1.0** (`feed <= -1 && feed != -1`), then the motion to the tip and a **vector entity [tip, axis point]**
  (pipe +0xc0); FUN_67dc4720 (slot 26) = unit(tip - axis point), FUN_67dc4ec0 (slot 39) fills the tool position: tip, axis point,
  that direction.
- Ported: each g 11 record = one motion to the tip (NCM_RAPID when feed < -1.0, else NCM_LINE), with its axis point
  (NcMotion.has_ax / ax). Tips in world as section 2 (backplotbnci's own transform of the records: NOT DECODED - ours: the
  display's, so the backplot path lies on the displayed one).
- **Vectors**: drawn when `bp_5axisvector_on` (19019, Options 3320 "Display vectors" in the "4-5 Axis tool vectors" group,
  formats/backplot.md 13.1; default n): FUN_66da4ba0 colours them `bp_5axisvector_color` (19018, default 11) for a feed move with
  colour codes on, else `bp_rapid_color` (formats/backplot.md 12.3 / 13.2), width 2. Ours: a plain line (the line width, Length 19023 /
  19024, Connect Bottom / Top 19020 / 19021, Shade 19022 are NOT DECODED here - their reader in backplot.dll was not found; the
  ModelVisualOptions load FUN_67d71160 / FUN_67d716a0 only copies them, refs_vec.txt). A rapid move's vector is hidden with the rapid.
- **Tool orientation: NOT DECODED.** The tool draw FUN_66d78a00 (backplot.dll) builds its matrix through FUN_66d5be50 / FUN_66d5df10 /
  FUN_66d6a720 (not read); whether it uses slot 39's direction is not shown. The tool is drawn upright at the tip as for 3-axis moves
  (PENDING M-6).
- Verify (ours, a z-map with a vertical tool) does not cut g 11 motions (verify.c vf_cut): multiaxis Verify is not supported.
- The cutter-comp-in-control option (FUN_66d19c90, first multiaxis op) stays disabled: which op it reads is not read (TODO).

## 4. Post

post_collect_events refuses an op holding g 11 records: "operation N is a multiaxis operation (5-axis moves): there is no 4 / 5-axis
post (decision M-3) - leave it out of the post". Before, such an op was posted as its tool change only (stored_events skipped g 11).

## 5. Checks

- `tools/tests/mx_display_test.sh` (tools/tests/mx_display_test.c) on the 147 parts (2017 + X9, list tools/tests/data/mx_display_parts.txt)
  with g 11 records: **283 ops, 1,299,497 records, all OK** - per op the loader read every g 11 record of the section (Op.n5ax = the
  section's count), the op's polylines hold exactly the tips in record order (world through 1013 / 1014), rapid / feed as the feed;
  263 ops checked point by point, 20 5-axis drill ops (g 11 mixed with 81 / 100 records, drawn by the 3-axis drill rule) by count.
  Branch nci-display-fix adds the 58 2018 parts with g 11 records: 205 parts, 397 ops, 2,206,228 records, all OK (section 7.4).
  Opcodes covered (ops): 28 drill (20), 29 curve (37), 45 flow (26), 46 rotary (13), 47 Merged NCI (2), 48 swarf (8), 110 multisurface (10),
  112 port (6), 113 circle mill (2), and the ModuleWorks multiaxis 440-447 / 450 (159).
- Scenes: op `mx_disp_rotary` (ROTARY 4 AXIS AXIAL CUT, ops 1 / 2) and `mx_disp_curve` (CURVE 5 AXIS CURVE TYPE 3D CURVES, ops 1 /
  3): the parts open with their paths (iso view), Post refuses; misc `mx_bp_curve` / `mx_bp_curve_vectors`: Backplot of the Curve op
  without / with vectors.

## 6. Mastercam 2018 parts: the NCI record layout (branch nci-display-fix, 2026-12-02; ported: mcam_load.c mcam_nci_rec / mcam_nci_norm)

No Mastercam 2018 DLL is at hand (<windows> holds X9 only), so the layout is **measured**:

- Every record of a 2018 part (file major 0x14) is 8 bytes longer than its 2017 counterpart (all 75 record kinds of the corpus; g 11:
  0x20 longer). The 2017 header's u32 +0x10 (the NCI file position) and u32 +0x14 (bnci_bytes = size + 2; formats/nci_writer.md 2)
  are a u64 +0x10 and a u64 +0x18: checked on every record of the 87 2018 parts with NCI (2,110,968 records: +0x18 = size + 2, +0x10
  grows with the file offset; the same holds for the 2017 u32 fields on 2,015,557 records). Every field from 2017 +0x18 on is
  therefore 8 bytes later (-2's op id +0x24, g 11's tip +0x20, ...).
- With those two fields narrowed, the 75 parts saved by both 2017 and 2018 (emastercam-training 2017 / 2018 folders, same file
  name) have 140 op sections matched by op id; the 111 with the same record sequence hold **1,388,060 of 1,389,744 records byte for
  byte equal** to the 2017 records from +0x18 on (scratchpad pairchk.py; the 1,684 others: 1,500 g 11 records of GAP SETTINGS
  whose tip / axis / feed agree to 1e-6 and other bytes differ, the rest regenerated -2 / -3 / 1002 / 1013 / 1016 / 20001 / 20004
  values). The other 29 sections were regenerated (another record sequence).
- g 11's last 0x18 bytes (2018 +0x78: three doubles, non-zero in 205,690 of 906,731 records, e.g. PROJECT CURVES (-0.118, -0.557,
  1.388)): **NOT DECODED** (not read; plot_bnci reads none of it in 2017).
  **Branch y2018-save (2026-12-02)**: measured per op against the tip and the tool (formats/mcam_2018.md 5): 0 in the classic multiaxis
  ops, = the tip in 21 ModuleWorks-family ops, on the ball (sphere radius r about tip - r * unit vector) / at dia / 2 from the tip for
  flat tools in the others - a tool-surface point; its meaning stays NOT DECODED. mcam_nci_rec keeps it at 2017 +0x70, mcam_nci_widen
  writes it back (round trip of all 87 2018 parts byte for byte).
- Ported: `mcam_nci_rec(major, src, size, buf)` copies a record into the 2017 layout (bnci_read_from_disk's zero-filled 0x370-byte
  nci_bin), `mcam_nci_norm` rewrites a run of records in place. The display (`nci()`), `mcam_op_nci_section` (its sections are
  always the 2017 layout; `mcam_op_set_nci` reads them as such) and Backplot / Stock Setup NCI extents (nc_post.c read_part_nci) use
  them; g 11 of a 2018 part is no longer left out. A part newer than 2018 (> 0x14; refused on open except through
  mcam_unwrap_2020): its layout NOT DECODED, g 11 still left out.
- Checks: `tools/tests/nci_display_test.sh` (section 7.4) on the 87 2018 parts with NCI: 209 op sections, each the section of an
  OP_ID op (no phantom op: before, every section's op id was read 8 bytes early and all toolpaths landed on one or more invented
  ops), every tool change's tool number +0x24 = the op's part tool (192; 17 lathe ops have no TL_ID tool), the drawn points =
  the records' points in order (the seq check, 74 ops; arcs / drill ops by count). The 2017 / 2018 pairs draw identically:
  117 op ids with the same polylines / points / coordinate sum; 23 differ, every one a renumbered or regenerated op (another record
  sequence or count in the stored NCI). mx_display_test (section 5) now includes the 58 2018 parts with g 11 records: 114 ops /
  906,731 records OK.
- **Not changed (TODO)**: the other readers of the stored NCI still take the 2017 offsets on a 2018 part - the post (post_read_part /
  stored_events: its ops have no toolpath there), Transform (cam_xformop.c), Reverse toolpath (nci_reverse.c), post values
  (cam_postvals.c), bnci_update.c, mp/nci_ascii.c and the save's NCI segment copy (mcam_saveops.c). And the **2018 OP_ID record**
  has 8 more bytes at +0x6e (measured on CUT TOLERANCE.mcam 2017 / 2018: 0x2938 / 0x2940 bytes, 2017 +0x6e.. = 2018 +0x76..), so the
  loader reads a 2018 op's comment, Operations Manager order (+0xe6), dirty flag and tool slot (+0x5ac) 8 bytes early (pre-existing;
  nci_display_test reads the slot at +0x5b4 for its check).

## 7. 3-axis records in a tool plane (branch nci-display-fix, 2026-12-02; ported: mcam_load.c nci(), nci_arc_tp)

mccore plot_bnci takes every motion record through the op's tool plane (bp_nci_view, bp_t_origin from 1013 / 1014, section 2), not
only g 11. Before this branch the 3-axis records were drawn as stored (tool-plane coordinates), so an op on a Front / Right / custom
plane, an op with a work origin, and every lathe op was misplaced. Sources: **core** l. = `~/mastercam-re/work/mxd/core_draw.c`;
**wcs** = `~/mastercam-re/work/ncifix/mc_wcs.c` (mastercam.dll DumpDecomp of view_to_world @180341520, init_plot_vars @18044ab50,
plot_drill_move_wcs @18044bb10, plot_to_3d_arc_wcs @18044c0a0).

### 7.1 The rule

- (Branch nci-display-fix kept identity planes - view < 2, origin 0 - drawn by the old rules; branch nci-display-fix2 draws them by
  the rules below as well: section 8.)
- Every plane, and **every lathe op** (1013 +0x50 in 100..199 -> bp_lathe_op, core l.3225-3226):
  - **G0 / G1** (core l.2913-2933): point +0x20 + origin -> plot_to_3d_pt_wcs (mc_plotwcs.c): view_to_world(p, bp_nci_view), a line
    from plot_prev_3d_pt only when plot_prev_pt_valid. A lathe record with +0x40 bit 0x200 / 0x1000 / 0x800 is not drawn and calls
    init_plot_vars (core l.2923-2931; 3 corpus records).
  - **G2 / G3** (core l.2934-2968, wcs plot_to_3d_arc_wcs): section 7.2.
  - **81 / 100** (core l.3031-3184): plot_drill_move_wcs (section 8, ND-3; branch nci-display-fix drew the old identity shape here).
  - **First-point rule**: the tool change (draw_bnci case 1002 -> init_plot_vars; lathe also plot_bnci case 1000-1003, core
    l.3219-3222) clears plot_prev_pt_valid and sets plot_prev_3d_pt = 0 (wcs init_plot_vars), so the first move after it is not
    connected to anything; an arc as first move would start at world 0 (none in the corpus: every first move after a tool change is a
    G0 / G1 / g 11).
  - A mill 1013 whose view differs from the last 1013's (unless a lathe 1013 came last) also calls init_plot_vars (core l.3238-3252;
    5 corpus 1013 records after a tool change change the view).
  - **Lathe views**: bp_nci_view = +0x32 as stored (core l.3227-3237: no scratch view; 1014 is not applied), the origin always on.
    Views 2..18 from the built-in table (mcam_std_view); a lathe view above 18 is the part's own view by its in-memory number, which
    the stored view numbers do not give (mcam_add_view): **NOT DECODED** - the op's records are left out (McamFile.nci_left; the
    corpus' lathe ops use views 5 and 13). A g 11 record in a lathe op is not drawn (plot_bnci case 0xb tests bp_lathe_op == 0).
  - **Rotary axis**: section 10 (branch nci-display-fix left a mill op with +0x80 != 0 in a non-identity plane out; ND-5). Lathe ops:
    bp_rot_axis = 0 (core l.3219-3221; their +0x80 is another field).
  - The GAF renderer (FUN_1800a3430, core l.1824-2589, used when UseGAFToolpaths) takes the same bp_nci_view / bp_t_origin for G0 / G1
    (FUN_18007af90 at its l.422), G2 / G3 (bnci_world_points, world_to_view / view_to_world l.440-502) and g 11 (l.618).
- Ours: the origin is always added (Mastercam: when a component's |value| > tol, section 2); nothing else.

### 7.2 Arcs in a tool plane (nci_arc_tp)

plot_bnci adds the origin by the arc plane +0x18 (core l.2938-2963): plane 0 (x, y; depth z +oz), 1 (y, z; depth +ox), 2 (x, z;
depth -oy). plot_to_3d_arc_wcs: the start = world_to_view(plot_prev_3d_pt, bp_nci_view) (wcs l.356); the arc's frame and direction
flag: plane 0 = the view's (x, y, z), cw flag = G2 (local_2b17 = param_9, wcs l.336 with sVar21 0 / sVar16 1 / sVar18 2); plane 1 =
rows (+0x58, +0x60, +0x50) = (y, z, x), cw = G2; plane 2 = rows (+0x50, +0x60, -+0x58) = (x, z, -y), cw = **G3** (wcs l.329
`local_2b17 = param_9 == 0`, the depth negated l.482 `uVar7 ^ 0x80000000`); the arc from the start's depth to +0x30 along its normal
(FUN_18044abf0 / FUN_18021ee90(arc, start depth, param_7)); afterwards plot_prev_3d_pt = view_to_world(end u, end v, depth = +0x30
in plane 0, the start's in planes 1 / 2) (wcs l.630-650). The polyline uses add_arc's chord rule (3 degrees). Not ported: the
`|end - centre| < nc_tol` test (no arc then; nc_tol's value NOT DECODED). Corpus: 100 plane-0 arc records in mill tool planes, 16
plane-2 lathe arcs.

### 7.3 Corpus (2017 / X9 / 2018 parts with NCI, ~/mastercam-re/files + the samples folder: 293 parts, 662 op sections)

- Non-identity tool planes: 61 ops - mill views 2 / 5 / 9 / 19 / 21 / 25 / 28 / 29 (g 11 ops: unchanged, section 2), view 1 with a
  work origin (WCS_EX-0_PROGRAMMED, 2 ops per version), and the lathe ops (TUTORIAL #1 TURNING (X9 / 2017, views 5 / 13), tien.mcam
  (2018, view 5)).
- **First tip = the tool change's world position** (nci_display_test "first"): for every 3-axis op in a non-identity plane the first
  drawn point = view_to_world(+0x50 + origin) of its tool change (mill 11 ops "tplane"; lathe 28 of 30 ops with bnci_wr_l1002's
  first position +0x58, formats/lathe_nci_records.md 3 - the 2 others start with a flagged lathe record); the g 11 ops: SWARF OUTPUT
  FORMAT 4 AXIS HORIZONTAL's first tip = +0x50 itself ("world", as section 2 measured); the view 5 / 19 g 11 ops' first tip is not
  the tool change position, as in 82 of their Top-plane counterparts (unchanged).
- Drawn points = the records' converted points in order (seq OK) for every G0 / G1 / g 11 op; arc / drill ops by count.
- Parts whose drawing changed against branch mx-display (2017 / X9, opdump of every op): WCS_EX-0_PROGRAMMED (.mcx-9, .mcam: ops 1 /
  3, view 1 with origin), TUTORIAL #1 TURNING (both versions: 7 lathe ops each), MULTIAXIS ROUGHING FALSE FLOOR.mcam (op 6, view 19 +
  origin), AEROSPACE.mcx-9 / SWARF 5-AXIS_RAILS-AEROSPACE PART.mcx-9 (op 1, view 25 + origin), TOOL AXIS CONTROL -RELITIVE TO
  DIRECTION-1 LINE.mcx-9 (ops 5 / 6 / 8 left out (rotary), op 7 view 5 converted). The other 195 2017 / X9 parts: every op identical.

### 7.4 Checks

- `tools/tests/nci_display_test.sh` (tools/tests/nci_display_test.c, parts list tools/tests/data/nci_display_parts.txt: the 293 parts
  with NCI of majors 0x12-0x14): per op section the phantom check (its op id is an OP_ID op), the tool check (each tool change's
  +0x24 = the op's part tool), the first-point class and the drawn-point sequence. Result: **662 ops (61 in a non-identity plane),
  tool ok 603 / DIFF 0 / none 59, first world 3 / tplane 42 / both 358 / other 222 / none 37, seq OK 486 / DIFF 0, phantom 0**
  ("other" = g 11 ops whose first tip is not the tool change point, drill / no-motion ops; "none" = no tool change in the section;
  arc / drill / lathe-flag / no-tc / rotary-left-out ops counted, not compared).
- mx_display_test (section 5): 205 parts, **397 ops (30 mixed), 2,206,228 g 11 records OK** (283 2017 / X9 ops as before + 114
  2018 ops).
- Screenshots (offscreen, iso view, before = branch mx-display, after = this branch): MULTIAXIS ROUGHING FALSE FLOOR.mcam (op 6,
  view 19: before at the world origin beside the part, after on the false floor pocket), TUTORIAL #1 TURNING TOOLPATHS.mcam (lathe:
  before far from the part, after along the profile), AEROSPACE.mcx-9 (op 1, view 25: before far off the part, after on the part
  face), ROTARY 4 AXIS AXIAL CUT.mcam 2018 (before no path, after the same star as the 2017 part), the user's millturn.mcam_8 (Top
  view: before the lathe passes ran diagonally off the part - plane-2 arcs reversed, untransformed; after they follow the profile).
- Suites vs rg_m9: re-blessed 51 op scenes on lathe.mcam_8 / millturn.mcam_8 (only op pts counts change: lathe ops converted, C-axis
  ops 9-11 / 13 left out by ND-5) and planes pl_open_cplane (WCS_EX-0_PROGRAMMED: view 1 + origin, the 5 tool-change start points
  gone) / pl_open_wcs_origin (TURNING lathe ops); every other scene, fileop 205 / 205 unchanged (formats/TODO.md 2026-12-02).

## 8. Top planes by Mastercam's rules (branch nci-display-fix2, 2026-12-02; formats/user_decisions.md ND-1 .. ND-3 resolved by the Mastercam-default rule)

Branch nci-display-fix kept three deviations so that identity-plane (Top, origin 0) output stayed byte-identical. That constraint is
lifted (the user's standing rule: do what Mastercam does); `nci()` (mcam_load.c) now has one path for every plane:
- ND-1 **plane-2 arcs** (x, z) on Top: nci_arc_tp (section 7.2) - depth -y, G3 = clockwise (wcs l.329 / l.482), the arc from the
  start's depth to +0x30 and plot_prev_3d_pt = (end u, end v, the start's depth) (wcs l.630-650). All 7,820 corpus Top plane-2 arc
  records hold +0x30 = -y, so these arcs now lie where the path is (before: mirrored, drawn the other way round). Plane-1 helical
  arcs keep the start's depth afterwards too (before: +0x30). Also new for every plane: no arc when |end - centre| < nc_tol (wcs l.386;
  mc_systol.nc_tol, config 1008 - the value of the units the program holds when the part is loaded), prev still moves to the end.
- ND-2 **no line from the tool change**: init_plot_vars (draw_bnci case 1002) leaves plot_prev_pt_valid 0, so the first move after a
  tool change starts unconnected (formats/mx_display.md 2 / 7.1). The old first point +0x50 is gone from every op (358 corpus ops
  had it equal to their first point; g 11 ops: a line from +0x50 to the first tip is gone).
- ND-3 **drill points** (81 / 100): `nci_drill` = mastercam.dll plot_drill_move_wcs @18044bb10 (mc_wcs.c l.96-176): rapid to
  (x, y, P8), rapid to (x, y, P9) when |P8 - P9| > tol, feed to (x, y, depth), then set_bp_pos (x, y, P8) - no line back up; the
  next point's rapid starts there. plot_bnci case 0x51 (core l.3031-3158): point +0x20 / +0x28 / +0x30, start point (param_7) +0x88 /
  +0x90 / +0x98, P8 = +0x98, P9 = +0x98 - +0x68 + +0x70 (mill; +0x68 / +0x70 = B / R - p.z, formats/nci_writer.md 10, so P9 = R when
  the start is B); lathe: P9 = +0x98 - s1 * +0x68 + s2 * +0x70, s1 / s2 = -1 when (+0x98 - +0x30) * +0x68 / +0x70 <= 1e-12, else 1;
  case 100 (l.3159-3184, mill only): point +0x20.., start point +0x58 / +0x60 / +0x68, P8 = +0x68, P9 = +0x68 - +0x38 + +0x40. The
  origin is added to the point, the start point and P8 / P9 (z). The **100 records are drawn now** (the later holes of a cycle; before
  only the first hole of each cycle). Mill, when the start point is not on the hole's axis (|start.x - x| > tol or |start.y - y| >
  tol or start.z < depth): plot_5ax_drill_move_wcs @18044b400 (~/mastercam-re/work/ncifix2/mc_rot.c): rapid to the start point,
  rapid to start + unit(start - point) * (P9 - P8) when |P8 - P9| > tol (the start itself when |start - point| <= tol), feed to the
  point, position = the start point; with bp_rot_axis type 2 its first rapid is drawn as type 3 (l.98-108, section 10). tol =
  mc_systol.tol (config 1000).
- Corpus effect (nci_display_test before / after, 293 parts / 662 ops): 226 op lines change - 61 G0 / G1-only ops lose the +0x50
  point (seq still OK, pts - 1), 111 arc ops, 45 drill ops (100 records drawn, the shape), 6 no-tc ops, 3 TOOL AXIS CONTROL ops
  (section 10); every other number of the summary line is unchanged (662 ops, tool DIFF 0, seq OK 486 / DIFF 0, phantom 0).
- Screenshots (offscreen, iso, before = branch nci-display-fix's build, after = this branch): BLOCK.mcam (2017 Handbook Volume 1;
  before only the first hole of each drill op, after every hole with the rapids between them at the start height), STEEPSHALLOW.mcam
  (plane-2 arcs: no visible change at the fit scale), millturn.mcam_8 and TOOL AXIS CONTROL (section 10).
- ND-4 (the origin always added; Mastercam: a component only when |value| > tol) stays PENDING.

## 9. Not done

- Backplot tool tilt (section 3, PENDING M-6); vector line width / length / connect / shade options.
- Backplot of 3-axis records in a non-identity plane: Backplot (nc_post.c stored_events) still plays them as stored (backplotbnci's
  tool-plane handling NOT DECODED); the 2018 layout is read there (read_part_nci), the post (post_read_part) is not.
- 2018 parts: done on nci-display-fix2 (sections 11 / 12) but the save of new ops into a 2018 part (section 12).
- Rotary axis types 1 / 3 (section 10), the same-tool continuation between ops (section 2), lathe views above 18.
- (5-axis drill: done on nci-display-fix2 - plot_5ax_drill_move_wcs, section 8.)

## 10. The rotary axis of the tool change (branch nci-display-fix2, 2026-12-02; ND-5; ported: mcam_load.c nci_plot / nci_rot_type)

Sources: **core** = ~/mastercam-re/work/mxd/core_draw.c (mccore plot_bnci, rotary_axis_bnci_to_params); **wcs** =
~/mastercam-re/work/mxd/mc_plotwcs.c, ~/mastercam-re/work/ncifix/mc_wcs.c (mastercam.dll); **rot** =
~/mastercam-re/work/ncifix2/core_rot.c (mccore draw_rotary_line_wcs @1805fb0d0, draw_wrapped_arc_wcs @1805fc050,
draw_wrapped_line_wcs @1805fc9e0) and ncifix2/mc_rot.c (mastercam.dll plot_5ax_drill_move_wcs @18044b400), DumpDecomp 2026-12-02
(run1.log / run2.log there).

- plot_bnci case 1000-1003 (core l.3203-3222): a mill op calls rotary_axis_bnci_to_params(+0x80, +0x88, bp_nci_view, +0x35,
  &bp_rot_axis); a lathe op sets bp_rot_axis = 0 and calls init_plot_vars.
- rotary_axis_bnci_to_params @1805fee00 (core l.5269-5383): rot_axis_rec +0 (type) = 0, +0x10 = +0x88 (the diameter), +0x18 =
  rotax_zero, +0x20 = +0x35; then by +0x80: 1 / 2 / -1 / -2 -> type 1 (+4 = the view's axis by FUN_1805fe760, +6 = 1 / 2);
  0xb / 0xc / 0xd -> type 3 (+2 = 1, +4 = 1 / 2 / 3, +6 = 2 / 1 / 2); 0x15 / 0x16 / 0x17 -> type 2 (the same +4 / +6); any other
  value -> type 0.
- Where the type matters (every other use draws the plain line through view_to_world):
  - plot_to_3d_pt_wcs (wcs mc_plotwcs.c): a **rapid** (its NCI_GCODE 0) under type 3 -> draw_rotary_line_wcs; any move under type 1
    with the diameter > tol on a mill op -> draw_wrapped_line_wcs; else drw_3d_line.
  - plot_to_3d_arc_wcs (mc_wcs.c l.535-609): type 1 with the diameter > tol (mill) -> draw_wrapped_arc_wcs; else the plain arc.
  - plot_to_3d_pt (g 11, mc_plot.c l.229-283): type 1 with bp_simul_rot != 0 -> draw_wrapped_line.
  - plot_5ax_drill_move_wcs (mc_rot.c l.98-108): its first rapid with type 2 is drawn as type 3.
- Ported (nci_plot): type 0 / 2, and type 3 feeds, draw the plain line - so **type 2 ops are drawn as any op** through their tool
  plane. **Not ported (moves left out, McamFile.nci_left; the position still moves, as plot_prev_3d_pt does)**: type 3 rapids and type-1
  wrapping. draw_rotary_line_wcs (rot l.3-424) spirals the rapid about the axis in a frame built from plot_bnci's DAT_18142cf68 /
  DAT_18142cf50 (their writers not read), Plane(matrix, origin, 3 / 1), Plane::operator-=, PlaneBase::GetShortViewNo and find_view_k,
  with a segment count from the screen scale (get_x_scr_scl: the drawing depends on the zoom); draw_wrapped_line_wcs /
  draw_wrapped_arc_wcs are dumped (rot l.425-746) but no corpus or user op has type 1 to check them against; bp_simul_rot (g 11) NOT
  DECODED.
- **The user's millturn.mcam_8** (~/mastercam-re/files): ops 9 / 10 / 11 (C-axis drills, views 19 / 21 / 3) and 13 (Contour, view 4)
  have +0x80 = 0x15 (type 2, +0x88 = 0) and draw again; op 12 (view 1, type 2) as before. nci_display_test on the part: ops 9 / 10 /
  11 / 13 "first tplane" (the first drawn point = view_to_world of the tool change's +0x50, as for every converted op), op 13 seq
  "arcs", tool ok. Op 11's second hole (a 100 record whose start point lies below the point on the view's z: plot_5ax_drill_move_wcs)
  has its first rapid left out (the C-axis turn, type 2 -> 3): F.nci_left = 1 for the part. **Checked against Mastercam's own
  pictures**: the part's setup sheet ~/mastercam-re/files/millturn.pdf (Mastercam's Setup Sheet Report, Top view per op) shows op
  10's drill line (page 11) from upper left to lower right ending at the axis, op 9's (page 12) from upper right to lower left, op 13's
  contour (page 14) right of the origin, op 11's cross drill (page 10) along Y at x ~ 0.5 through both sides - our lines: op 10
  (-0.084, 1.389, 0) -> (0.843, 0.064, 0), op 9 (1.276, 0.554, 0) -> (0.349, -0.771, 0), op 13 at x 0.68 .. 1.08, op 11 (0.512, +-0.600)
  -> (0.512, +-0.290) (the rotary rapid between the two sides left out).
- TOOL AXIS CONTROL -RELITIVE TO DIRECTION-1 LINE.mcx-9 ops 5 / 6 / 8 (+0x80 = 0xb, type 3): feeds and arcs drawn, the G0 rapids left
  out (21 moves). nci_display_test counts these ops as "rotary" (count only).
- Screenshots (offscreen, iso): millturn.mcam_8 before (branch nci-display-fix: ops 9-11 / 13 missing) / after (the C-axis drill
  lines through the part, the Bottom contour below it).

## 11. Mastercam 2018 OP_ID records (branch nci-display-fix2, 2026-12-02; ported: mcam_load.c mcam_op_rec)

Measured (no 2018 DLL at hand) on the 262 part pairs saved by both Mastercam 2017 and 2018 (emastercam-training 2017 / 2018 folders,
the same file name, both loadable; scratchpad tools opcmp.c / twin.c): 119 ops matched by op id, 112 with a 2018 record 8 bytes longer
(0x2938 -> 0x2940 for 2D ops), 7 with 7 bytes (Handbook Volume 2 / SWARF 3D ops, 10623 / 10630 bytes).
- The 8 bytes are **not** at +0x6e (branch nci-display-fix's note, measured on one op with an empty comment, was wrong): record +0x00 ..
  +0xe7 are the 2017 fields in place (+0x40 .. +0xe7 equal in every pair but the version stamp +0x48 / +0x49: 18,535 / 18,816 bytes),
  so the **comment +0x6e and the Operations Manager order +0xe6 were always read right**. op +0x80 / +0x84 (record +0xe8 / +0xec: the
  -2 / -3 NCI positions written by bnci_wr_sos / bnci_wr_eos, mcam_saveops.c) are u32 in 2017 and **u64 +0xe8 / +0xf0** in 2018 (high
  halves 0 in all 112; zero / non-zero alike in 100), and every field from 2017 +0xf0 on is 8 bytes later: 2017 +0xf0.. = 2018 +0xf8..
  in 1,093,695 of 1,155,024 bytes (the rest: parameters of regenerated ops). Byte dumps of +0xe0 .. +0x100 (BLOCK.mcam ops 1-6,
  CONTROL HORN, WCS_EX-0_PROGRAMMED, ...) show the two widened positions directly.
- So the loader read the regen flag (+0xfc), the tool slot (+0x5ac) and every op parameter beyond +0xf0 (dialogs, regeneration, post
  fields, groups +0x2f4 / +0x5bc) 8 bytes early on a 2018 part. Ported: `mcam_op_rec` keeps Op.raw in the 2017 layout (the two u64s
  narrowed); the save's write-backs into a kept 2018 record (+0x148 / +0xfc / +0xff, the post-value fields, the group ids read from the
  base) add 8 (mcam_saveops.c).
- Check (twin.c, 119 twin ops): comment equal 118 (the other: CUSTOM APPLICATION PORT EXPERT, a real comment added in 2018), order
  equal 103 (16: ops reordered between the saves), regen equal 118 (before: 53), slot -> tool number equal 89 (30: the same slot,
  tools renumbered between the saves, e.g. AREA TYPE 239 / 290), and **the 2018 op's NCI tool number = its slot's tool in 118 / 118**
  (before: 0 / 118). nci_display_test reads the slot from the loader now (its +0x5b4 workaround removed): tool DIFF 0 on all 87 2018
  parts.

## 12. The other stored-NCI readers on 2018 parts (branch nci-display-fix2, 2026-12-02)

- Readers routed through mcam_nci_norm (section 6): the post (nc_post.c post_read_part), post values (cam_postvals.c
  pv_nci_rewrite), Reverse toolpath (nci_reverse.c), Transform (cam_xformop.c), bnci_update.c, and mp/nci_ascii.c (mp_cli and the
  Mastercam-post path). Their results (Op.nci) are in the 2017 layout, as mcam_op_nci_section's.
- The save: a rewritten section (Op.nci: Reverse / post values / bnci_update) of a 2018 part is widened back to the 2018 layout
  (`mcam_nci_widen`: u64 +0x10 / +0x18 = size + 2, fields +8 - the inverse of the measured rule); a section with a g 11 record keeps
  the stored one (the 2018 g 11 tail is NOT DECODED) with a note. The kept stored sections are copied as they are (their layout).
  **Done on branch y2018-save (2026-12-02, formats/mcam_2018.md 6)**: new / regenerated ops saved into a 2018 part get 2018-layout
  OP_ID / TP_ID / NCI_ID / NCI records and a 2018 header; a section with g 11 records read from a 2018 part is widened with its tail
  (the stored copy is kept only for a g 11 record without one).
- Check, mp_cli (Generic Fanuc 3X Mill.pst) on the 2018 / 2017 twins with 3-axis stored ops: BLOCK, CONTROL HORN,
  WCS_EX-0_PROGRAMMED - the 2018 NC = the 2017 NC but the program-name line (before: nothing posted, "op 1: no NCI positions" -
  the OP_ID +0xe8 positions read as u32 halves); CHGREC_EX1_REV-A and CLEARANCE PLANE - the motion identical, the rest from the parts'
  own data (their NCI dumps differ: machine "Mill Default" vs "Generic Mill", the 1002 record's sequence increment 10 vs 2, a 950
  record / max spindle 50000 only in the 2018 part, hence I/J vs R arcs and S3056 vs S50). The app's post (offscreen, `post` step):
  CHGREC_EX1_REV-A 2018 = 2017 but the name lines (before: no NC); the other three refuse both versions alike (cutter compensation
  in control; before: the 2018 ones posted nothing without that message).
