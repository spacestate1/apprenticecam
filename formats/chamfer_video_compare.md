# Chamfer and deburring tutorial 7V3VMkKbsn8 against ours (2026-12-18)

Video: "7 Mastercam Chamfer and Deburring" (Machine Shop / Titans of CNC Academy, 9:43, uploaded 2020-04-22), **Mastercam Mill 2020**,
inch, the TITAN 1M part ("Mastercam Titan 1-M.emcam"). Videos show where to look only (user rule 2026-12-05): nothing here is a
source to port from. Ours follows 2017, so a difference may be the version. Files: `~/mastercam-re/work/videos/7V3VMkKbsn8/`
(video, `still/f_NNNN.jpg` = one frame per 2 s, frame N at (N-1) x 2 s, auto-subtitles `.en.srt`).

What it teaches: break the part's edges at the end of the job. (1) Solids > One Distance Chamfer 0.02 on the top edges (CAD only);
(2) the solid change dirties the toolpaths: regenerate, re-chain the op whose solid chain broke (Chain Manager > Rechain all);
(3) a Contour on the **bottom** edges of the model chamfer (solid edge chaining), Contour type **2D chamfer**, 1/2 chamfer mill,
width 0.02, bottom (tip) offset 0.05, **Depth 0 absolute** (the chamfer depth comes from the width + offset, "if you don't change this
to zero it adds it"); outer chain CW, inner reversed to CCW, comp Left; start point moved; Backplot; (4) "pro tip": External corner
break radius 0.01 on the outside profile's rough and finish 2D contours (vertical edges deburred), regenerate, Verify.

How ours was tried (offscreen, scratch config, master cf5e4531 and branch video-7V3VMkKbsn8): we do not have the 2020 part, so a
stand-in was drawn in a new inch part: Rectangle 4 x 1.9 extruded 0.75 down, a 3 x 1.1 pocket cut 0.4, One Distance Chamfer 0.02 on
the eight top edges; Contour on the two wireframe rectangles (Z 0 = the walls' XY, the same 2D chains the solid's lower chamfer edges
give), 1/2 CHAMFER MILL and 3/8 FLAT ENDMILL from a copy of the shared mill_inch.tooldb. Scripts and outputs:
`<scratch>` (run.sh, cham_script.txt, wt_*.txt / .m / .nc).

## Step by step

| # | Step | Video | Mastercam (video) | Ours | Status |
|---|---|---|---|---|---|
| 1 | Solids > One Distance Chamfer on an edge, Distance 0.02 | 0:20-0:50 | panel Basic / Advanced, Name, Propagate along tangencies, Mitered corners, Selection, Distance | panel "One Distance Chamfer", the same options (2017); 8 edges picked, 0.02 built (OCCT) | same |
| 2 | Toolpaths dirty after the solid change, Regen all | 1:31-1:48 | the ops on the solid's chains turn dirty | round 2: an op chained on a body made here stays **clean** after a new One Distance Chamfer on that body (oporder dirty 0). Edits of a part solid's stored history and Regen Solid do dirty them (solid_history.md 10.1, SldToolPOp replay -> list_op_check_ent). Round 3 (video-7V3-b): decoded - the new op goes in before the trailing SldToolPOps (FUN_180267170, config 8000) and they are regenerated, so every op on that solid goes dirty; ported (TODO.md) | same (round 3) |
| 3 | Rechain all in the op's chain manager (solid edge method) | 1:48-2:39 | right click in Chain Manager > Rechain all, edges picked again | round 2: cmgeom + Rechain all (12) with Solids mode works: the role's chains replaced, the op dirty | same |
| 4 | New Contour, solid chaining: Loop on, the **lower** chamfer edge; falls back to edges one by one | 2:39-3:45 | picks faces at first ("happens sometimes"), then Edge picks give the closed chain | round 2: the edge pick order is now Mastercam's psHit +0x28 = the distance from the ray's start (ps_select / sld_select): in the isometric view the two edges of a 45 degree chamfer are at the same depth and the one under the cursor wins - master took the upper edge (view depth only, ties by edge index). A Loop pick on the lower edge takes the reference face's loop: the mitred chamfer face (normal nearer Z) or, Other face, the side face - both 3D loops, so Loop is no use here, as the video found; Linked edges picked one by one give the chain | FIXED (pick order); Loop: same rule |
| 5 | Chain directions: outer CW, inner reversed to CCW | 3:45-4:00 | Chain Manager > Reverse | Reverse (25381) in the chaining dialog; round 2: Chain Manager Reverse chain (19) on a solid edge chain reverses it, the op turns dirty and regenerates from the other end | same |
| 6 | Tool: library, filter Chamfer Mill, 1/2 CHAMFER MILL; comment "CHAMFER THE EDGES" | 4:04-4:38 | Quick view: D 0.5, corner 0, feed 8.5568, 1069 rpm, H / D 319 | the same tool and the same Quick view values | same |
| 7 | Cut Parameters: Contour type 2D chamfer, Computer / Left / Tip, Sharp, Infinite look ahead on | 4:42 | as listed | as listed | same |
| 8 | Optimize cutter comp in control (grey) | 4:45 | unchecked | checked (the 2017 inch defaults op has 1, opdlg_fields.tsv 2144) | differs - defaults file (2017 vs 2020) |
| 9 | Internal corner rounding / External corner break on the 2D chamfer page | 4:45 | live (yellow) | greyed on master for 2D chamfer; FUN_180158ac0 disables them only for Control, Remachining or the defaults file (decomp/mcmill_all.c l.241450-241468) | BUG on master - fixed on int-m66 (ctour-off-stock 9c3e4167, in regression); not repeated here |
| 10 | Chamfer page: Chamfer width 0.02; Top offset / **Bottom offset** radios, bottom 0.1 -> 0.05; picture of the tool at the edge | 4:45-5:14 | 2020 page | 2017 page 2996: Width + Tip offset (defaults 0.1 / 0.1), no radios; the picture 1793 was missing | width / tip offset same; Top offset = 2020 only (version); picture FIXED (c09b6db2) |
| 11 | Depth Cuts, Break Through, Multi Passes, Tabs disabled; Lead In/Out on | 5:20 | tree icons | the same tree states | same |
| 12 | Linking: Clearance off 2.0, Retract 0.25 inc, Feed plane 0.2 inc, Top of stock 0 abs, **Depth -0.02 abs -> 0** | 5:31-5:46 | Depth shown as -0.02 Absolute | Depth 0.0 **Incremental** (the 2017 inch defaults op); all the rest the same. Decoded round 2: get_chain_depth_op (mccore 0x18089eb70, decomp/mccore_chain_depth_op.c), run by ctour_toolpaths right after the chaining, sets an ABSOLUTE depth to the chain's Z (op +0x138 when op +0x140 is off) and raises an absolute top of stock to the stock top / chain Z. So 2020's defaults op has an absolute depth and the -0.02 is the chain's Z; 2017's has incremental 0 (version). Ours kept an absolute record depth as it was: FIXED (a copied op with absolute -5 now takes the chain's -2, op scene gcdo_abs_depth) | 2017 default = version; rule FIXED |
| 13 | The toolpath: tool tip below the chamfer, two loops | 5:46 | picture only | tip Z -0.07 (= 0 - 0.02 / tan 45 - 0.05), pass 0.08 from the wall (tip dia 0.06 / 2 + 0.05), so the cone is 0.02 in at Z 0; outer CW climb, inner CCW; leads 100 % line + arc at the first entity's midpoint | same as FUN_18005b340 (CHAMF-1, 16 / 16 stored ops 1:1) |
| 14 | Lead in / start point moved in the Chain Manager | 6:04-6:20 | the inner chain first started in a corner, moved | ours: "Enter/exit at midpoint in closed contours" on (our defaults op). Chain Manager Start point (20) is greyed in ours. Decoded round 2: move_chain_start (mccore 0x180225de0, decomp/mccore_move_chain_start.c l.133) **refuses a chain from a solid** (debug_str "cannot move st. pt. of chain from solid!", nothing changes) - so in 2017 this step does nothing on the video's solid chain; for a wire chain it runs an interactive mover (FUN_180213df0 / FUN_180214ba0) NOT DECODED | 2017 no-op on solid chains; wire mover NOT DECODED |
| 15 | Backplot, S key stepping | 6:23-6:50 | tool shown at the edge | not run here | not checked |
| 16 | External corner break radius 0.01 on the outside profile's rough and finish 2D contours, regenerate | 7:00-8:36 | the corners of the cut get radius b | the field is live but the break **did nothing**: the offset port (ctoff_port) offset the unbroken chain entities. Outside profile, 3/8 flat, b 0.1: master's corner arc r 0.1875 about the corner, fixed r 0.2875 about (b, b) inside | BUG - FIXED (c09b6db2, FUN_180051990 l.56099-56113) |
| 17 | The same break on the 2D chamfer pass | - | (enabled, see 9) | fixed branch + int-m66 rule: chamfer pass outer corners r 0.09 = 0.08 + 0.01 about (b, b); the pocket's corners (concave from the tool) stay sharp | works with the fix |
| 18 | Verify: the small edge break and the chamfer | 8:36-9:08 | Verify with the stock, magenta chamfer band | master REFUSED ("its tool has no usable definition": vf_tl[256] by tool number). Round 2: a sorted table by tool number (cui_verify.c vf_tl_at) and cam_cli vsim's by tool index; T319 verifies: removed 0.41 in3, the same as with the tool renumbered to T1 (misc scenes verify_t319 / verify_t319_as_t1) | FIXED |
| 19 | Post | - | not shown | LinuxCNC post of the chamfer op: G20, T319, Z.25 / Z.2, G1 Z-.07, the loops with G2 R.08 corners, exit Z.13 then G0 Z.18 / Z.25 (as the stored chamfer ops) | ok |

Not in 2017 (version, nothing to do): the 2D chamfer's Top / Bottom offset radios, "Maintain sharp corners" under the wall stock and
the 2D / 3D pictures on the 2D contour's Cut page (8:00 frame), the Chain Manager panel look.

## Fixes on branch video-7V3VMkKbsn8 (c09b6db2)
- External corner break through the port: FUN_180051990 (decomp/mcmill_all.c l.56099-56113) calls ccomp_pock_from_ctour by b away
  from the cut with the roll's angle, then by b back with 0.01, and the pass offset starts from that ctour. ctoff_port (viewer/cam2d.c)
  now makes the two offsets through mcce_contour_offset (the same flags as the pass, ctour_prm +0x10) before the pass offset;
  ct_offset sets g_ctoff_brk. If the port refuses either offset the Clipper path on the broken polyline runs as before.
- HSTContourChamferPage 2996 picture 1793: DDX 0x701 -> MCUIBitmap +0x1578 (FUN_180156c00 l.240071), FUN_180156db0 l.240177-240186:
  0x6546 Ball / 0x6548 Bull / 0x6547 other (cui_opdlg.c pf_pic).
- Not changed here: the 1210 / 1211 enable rule for 2D chamfer - int-m66 (ctour-off-stock) already has FUN_180158ac0's rule; the
  branch merges onto int-m66 without conflicts (cherry-picked and tested there, below).

## Checks (c09b6db2)
postreg 0/16 (this branch, and int-m66 + this commit); chamfer_formula_test ALL PASS (both); contour_off_stock_test ALL PASS
(int-m66 + this commit); sess_post 0/10; save_reopen 0/52; op 8/1196 = area_tool_recalc (as the rg_m69 baseline) + six 2D chamfer
dialog dumps whose only change is the new picture line (re-blessed). New op scene rt_cbrk_out (outside cut, break 3, D 10: the
corners are G3 R8 arcs).

## Round 2 fixes (video-7V3VMkKbsn8, second commit set)
- Verify by any tool number: cui_verify.c keeps the run's tools in a sorted table by number (vf_tl_at) instead of vf_tl[256]; the
  refusal for tool >= 256 is gone; cam_cli vsim keys its tools by tool index. Misc scenes verify_t319 / verify_t319_as_t1 (T319 from
  the shared inch library, then renumbered to T1): the same 0.41 in3 removed, only the tool number lines differ.
- Solid edge pick order (cui_snap.c): Mastercam's psHit +0x28 distance from the ray's start (ps_select l.131-145 / 291-297 / 365-371,
  sld_select l.1838-1873) instead of the view depth; the nearest point recomputed in double view coordinates. Chain scenes
  sc_chamfer_lower_edge (master: the upper edge) / sc_chamfer_upper_edge.
- get_chain_depth_op (decomp/mccore_chain_depth_op.c) on a new op after its chaining: absolute depth = the chain's Z, absolute top of
  stock raised to the stock top / chain Z (cui_ops.c hf_gcdo). Op scene gcdo_abs_depth. Side effect, as the decompile says: a new op
  chained above Z 0 without stock now has its absolute top of stock at the chain's Z, so incremental clearance / retract sit above the
  chain (re-blessed: op_sld_contour_block, op_sld_pocket_hole, op_sld_reopen, rt_blendmill_sld, t1_ccomp_sld; solid sx_op_delete_all,
  sx_op_reopen_q, tpr_modfeat_contour, tpr_modfeat_rc_contour: top 0 -> 50, clearance / retract 25 -> 75; misc verify_mill_after_turn:
  the last retract Z 25 -> 45, the removed volume unchanged).

## Checks (round 2)
postreg 0/16; chamfer_formula_test ALL PASS; sess_post 0/10; save_reopen 0/52; verify_test OK; lathe_verify_test OK; stockmodel_test
PASS; stockmodel_ui_test PASS; cad 0 failed; op 9/1200 -> after the blesses above only area_tool_recalc (.nc / .txt, as the rg_m69
baseline); chain 2/132 = the two new scenes (blessed); misc 6/196 = four verify_* scenes whose parts come from local/test-parts (not in
the worktree: linked, re-run: 3 left = verify_mill_after_turn (above) + the two new scenes, blessed); solid 6/557 = ex_save / ex_save_edit
(baseline) + the four above; wf 1/577 = bbox_cyl_pushpull (baseline); planes 40/43 (baseline, the same count).

## Round 3 (branch video-7V3-b)
- New solid op -> toolpaths dirty: FUN_180262b50 -> FUN_180267170 (decomp/sld_regen/regen_rename.c l.1102-1222): McOpsFile add at
  FUN_180268fd0 (decomp/mcgeomsld_basic_primitive.c: the active count, stepped back over trailing toolpath ops when sldAddBeforeToolp,
  config 8000, mccore_wfhighlight.c l.11-12; initial value 1 at mcgeomsld 0x1803baa63); each active toolpath op after the insert is
  regenerated (vfunc 200 = FUN_18028f030 -> list_op_check_ent(solid, eptr, op id): every op with a TP record of the solid, solid_history.md
  10.1). Ported: cui_dirty.c dirty_after_new_sld_op from feats_commit (bodies made here: the bodies with a chain picked on them), cui_pedit.c
  pe_new_regen (a part solid: its trailing SldToolPOps). Solid scenes newfeat_dirty_8000y (op 1 on the chamfered body dirty, op 2 on the
  other body clean) / newfeat_dirty_8000n (nothing dirty).
- Chain Manager Start point: move_chain_start's mover decoded (chain_manager.md 3.1) and ported; op scenes csp_*.
