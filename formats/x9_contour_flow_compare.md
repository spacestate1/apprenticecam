# X9 contour flow (the user's video mc1.mp4) vs Mastercam 2017 vs ours (2026-12-06, branch x9-flow)

The user recorded Mastercam Mill X9 (Win7 VM) making a Contour on a 50 x 40 x 3.5 plate solid with two 6 mm holes
(`gate-bracket1.mcx-9`, not available here). The video stays outside git (<data-disk>/code/scripts/mc1.mp4); frame-by-frame
notes with every field value: ~/mastercam-re/work/videos/mc1/notes.md. Video items are cited "mc1.mp4 mm:ss". The video only
guides: what is ported comes from the decompiled Mastercam 2017 code (rule 2026-12-05); where X9 and 2017 differ, 2017 wins.

Ours was driven offscreen (Qt, QT_QPA_PLATFORM=offscreen) on the same plate built here (Rectangle 50 x 40 extruded 3.5, two
r 3 circles extruded as cuts) with a 10 mm flat end mill from the 2017 mill_mm.tooldb (scenes in the scratch runs; the chain
scene sc_face_hover_plate is in tools/tests/chain_scenes.txt).

| # | step | Mastercam X9 (video) | Mastercam 2017 (code) | ours |
|---|---|---|---|---|
| 1 | new Contour from the Toolpaths manager | right-click -> "Mill toolpaths" > "Contour" (mc1.mp4 00:03-00:05) | the same popup: OPMANRES MENU 780 position 0, item 3577 -> FT `ctour_assoc` (formats/opmanager_menu.md 2); the ribbon's 2D gallery too | **same** (cui_ops.c cm_items, MENU 780 layout) |
| 2 | the op before chaining | the tree shows "2 - Contour (2D) - [WCS: Top] - [Tplane: Top]", "Tool does not exist!", "Geometry - (0) chain(s)", "Toolpath - 0.0K" while chaining (00:05) | ctour_toolpaths @1800449f0 runs on an op that exists already (`lVar2 = *cur_op` at entry, `DeleteListAndDB(lVar2)` on No, decomp/mcmill_ctour.c l.525 / 578); the tree redraw during chain_it NOT DECODED | **differs**: the op is made at the dialog's OK (open_params / gen_commit). X9F-4 |
| 3 | Chaining dialog | "Select Contour chain  1", C-plane / 3D, Inside, Wait (00:06-00:10) | run_chain_dlg, prompt from chain_it(0x10ab) (formats/chaining.md) | **same** |
| 4 | Solids mode | Solids button; "Solid Toolpath Chain:" / "Select faces, edges, and/or loops"; Face / 3D (00:11) | FUN_1801edde0 (351), dialog 6518, prompt mcgeomsldres 441 (formats/chaining.md "Solid chaining") | **same** |
| 5 | hover a face | the face drawn light grey, its loops dashed yellow, green arrows on every loop before the click, a box cursor (00:13-00:15) | FUN_1804df930 -> sld_identify_from_cursor(.., highlight) -> FUN_180099aa0(face, 4) -> FUN_180259770(face, 1): the face's GAF AutoHighlighted flag = stipple list 0 (the face darkened by black alpha 0x40, auto_highlight_color dots through mask 0; formats/ui.md "Shaded face highlight (GAF stipple)"); cursor 0x20 (cur_set_cursor); no arrows before the pick (EraseArrows / DisplayChainArrow run in the pick, formats/chaining.md "Highlights and arrows") | **was missing, ported** (commit 8c4bc2d0): list 0 on the hovered face in the shaded displays. X9's lighter fill and hover arrows are X9 (X9F-1). Cursor images NOT DECODED |
| 6 | pick the face | the face select-yellow, arrows on its three loops (00:16) | a face pick = one chain per loop (ExtractToolPChainInput), sld_show_face_loop_arrow per loop; the face's GAF Selected flag (FUN_1800bc970 -> FUN_18025b140(face, 2, 1)): stipple list 1 in select_color | **same** for part solids; a face of a solid made here showed only the arrows - **ported** (sld_body_face_picked) |
| 7 | OK -> "2D Toolpaths - Contour" | Toolpath Type page (Contour / Pocket / Facing / Slot Mill, Chain geometry (1)) (00:17) | mcmillres 2755 title, dialog tree (formats/mcamui_dialogs.md) | **same** |
| 8 | the tool | no tool picked: the Tool page opened with "10. FLAT ENDMILL" #219 filled in while the part held only "6. DRILL" #112 (00:19-00:20) | InitOperation (decoded 2026-12-06, section "Default tool" below): the defaults op's tool if the part holds it; else a part tool of the defaults op's tool type / diameter (FUN_18004bcf0, TlMgr::FindId); else the first part tool that fits; else none. 2017 never takes a library tool here: with only a drill in the part the op has no tool | **as 2017** in this case (no tool; OK -> mccoreres 3837). Rules 1 and 2 ported 2026-12-06 (formats/default_tool.md) |
| 9 | Cut Parameters, Lead In/Out, Multi Passes, Tabs, Tab Cutoff, Home / Ref. Points | values in notes.md (00:21-00:27) | the same pages (formats/opdlg_port_audit.md) | **same pages**; values come from the defaults file |
| 10 | Linking: Depth -> Absolute, "Depth..." | the dialog hides, "Select point", a point on the plate's bottom edge -> Depth -3.5 Absolute (00:29-00:32) | the Linking page buttons: get_point (mccoreres 5321 "Select point"), the AutoCursor point's Z (formats/opdlg_port_audit.md, cui_opdlg.c lk_pick) | **same**: lkpick:5 + a click on the bottom / top edge gave depth 0.0 / 3.5 (the plate here runs Z 0..3.5) |
| 11 | OK -> "Cutter compensation not successful" | box "Warning" (00:33); generation went on (5.7K, 00:34) | DECODED (2026-12-06, section "Cutter compensation warning" below): a pass whose offset fails is skipped, one modal "Warning" per such pass, and the op's regen returns ok 0 -> keepOp | **ported**: the hole loops (r 3 < tool r 5) still give no pass (toolpath unchanged), now with one "Warning" box per failed pass and the keepOp question for a new Contour (Yes keeps the op with its toolpath, No drops it) |
| 12 | "Do you wish to keep this operation?" | caption "2D Toolpaths", Yes / No; **No** clicked, the op removed (00:34-00:36) | ctour_toolpaths l.576-579: `if (!ok && !keepOp()) DeleteListAndDB`; ok = edit_operation's out flag (`*ok = result == 1` in its dialog branches, decomp/mccore_edit_operation.c l.767-1072 - which branch is the Contour's not singled out) then bnci_section's; keepOp @18024d630 = message_box_yes_no(mcmillres 392, caption 2755, 2) | **was missing, ported for the Cancel case**: the new Contour's dialog Cancel asks it (Yes keeps the op dirty without a toolpath, as ms_keep_op; No deletes). After a failed generation ours still keeps the dialog open (asking there would leave failed ops dirty in the part and stop the post - op scene bracket_contour); the no-chain case NOT PORTED. X9F-2 |
| 13 | XFORM > Translate | classic menu; "Translate: select entities to translate"; the solid picked (00:38-00:41) | ribbon Transform tab (2017 has no XFORM menu); prompt mccoreres 3948 | **same** prompt (cui_xform.c); 2017 ribbon instead of the X9 menu |
| 14 | Solids manager, edit "Extrude Cut" | tree Solid > Extrude, Extrude Cut, Extrude, Stop Op; "Solid Extrude" panel Basic / Advanced: Name "Extrude Cut", Cut body, Target "Solid body", Chain 1, Distance 3.5000 / Through all, Draft 5.0000, Thin Wall, Plane Orientation "0,0,-1" (00:43-00:54) | the Solid Extrude panel (formats/extrude.md) | **same panel** (expanel.cpp, cui_extrude.c; "Through all", op names SLD_OPNAME) |

## X9 vs 2017 differences noticed
- Classic menus (XFORM, TOOLPATHS, SOLIDS) vs the 2017 ribbon; the right-click Toolpaths manager menu is the same in both.
- Solid chaining hover: X9 draws the hovered face light with dashed yellow loops and shows the loop arrows before the click. 2017's
  decoded hover is the GAF AutoHighlight stipple (list 0) and the arrows come with the pick.
- The default tool: X9 filled a 10 mm flat end mill (#219) with no such tool in the part; 2017's InitOperation (decoded, section
  "Default tool") takes only part tools.

## Ported on this branch
1. The hovered solid face in the Chaining dialog's Solids mode gets its AutoHighlighted flag (step 5); a Face item of a solid made
   in this session is drawn Selected (step 6). cui_sldchain.c sld_hover_update / sld_hover_face / sld_body_face_picked, cui_sel.c,
   cui_overlay.c. Screenshots before / after: the report.
2. ctour_toolpaths' keepOp question for the new Contour on its dialog's Cancel (step 12). cui_ops.c ct_keep_seed /
   ct_keep_question / ct_dialog_cancel, cui_opdlg.c pp_cancel. NC output unchanged (no op that generates is touched).

3. "Cutter compensation not successful" (step 11, decoded below): cam2d.c counts the passes whose compensation offset gives
   nothing (CamOp.ccomp_fail; the pass was already skipped, so no NC change); cui_ops.c gen_end shows one "Warning" box per such pass
   and, for a new Contour, asks keepOp before the commit (No: the op is not added; Yes: committed as computed); cui_dirty.c shows the
   boxes when a dirty op is regenerated. Op scenes ct_ccomp_warn / ct_ccomp_warn_no. Checked on the plate with two 6 mm holes and a
   10 mm flat end mill: wireframe chains (one hole loop fails: one box) and the solid face pick (both hole loops: two boxes); the
   toolpath is byte-identical to master's (tp 304 / 245 moves, same hash).

## Left out (with what is needed)
- Step 2, the op in the tree before / during chaining: the op lifecycle (InitOperation at the menu, chain_it on it, the tree redraw)
  is a larger change of cui_ops.c's pending-op model (X9F-4 answered: keep).
- Step 8, the default tool's first two rules (X9F-6): ported 2026-12-06 (branch deftool, formats/default_tool.md); left out there:
  the previous op as the source with config 17028 (DT-1: ported after, default_tool.md 6) and the order of tools without TlMgr data (DT-2: kept).
- What the Toolpaths manager's Regenerate does with the ok 0 the warning leaves (FUN_180105130's caller in RegenSelected): NOT
  DECODED; ours regenerates the op and shows the boxes.
- The keepOp question when the chaining ends with no chain (an op without chains is not a CamOp here).

## Cutter compensation warning (decoded 2026-12-06)
- FUN_18005b340 (decomp/mcmill_ctour.c), per chain, depth and pass: with a ctour of 2 records or more (l.1674 `iVar11 < 2` -> ok 1,
  no offset: one record = one line) it calls FUN_1800518b0 (l.1813). Ghidra keeps 4 of its 18 arguments; from the disassembly
  (mcmill.dll 0x18005ccb7-0x18005cd5d): rcx = the ctour array, rdx = &depth, r8 = &count, xmm3 = the offset distance (dVar42: D/2
  when cc_in_computer, + stock, + the multi-pass spacing), stack args = (first depth, last depth, first pass, last pass, ...), and the
  last one (rsp+0x88) = r15 = FUN_18005b340's own ok pointer (param_4, `mov r15, r9` at 0x18005b3dd). FUN_1800518b0 (0x1800518b0)
  passes it on as FUN_180051990's param_21 (the wrapper's [rsp+0x148]), with param_20 = 0 and the ctour as both param_1 and param_2.
- FUN_180051990 (decomp/mcmill_all.c l.55862): Optimize cutter comp in control (comp type 1, D > tol, op +0x56c, contour type in
  0x35): ccomp_pock_from_ctour(d + 1.01 D/2) into param_21 - failure returns with ok 0; else with a distance > 1e-12 or a corner
  rounding / break radius: the corner offsets and the plain ccomp_pock_from_ctour(d, side, ..., ok) - failure returns with ok 0
  (l.56095-56137); comp off (type 4) with distance 0: ok 1. ccomp_pock_from_ctour (mccore 0x1805d5e50, formats/lathe_toolcomp.md
  3.1): ok 1 for |d| <= 1e-12; else ok 1 only when ccomp_pock succeeds with at least one entity - an offset that leaves nothing fails.
- Back in FUN_18005b340 (l.1831-1837, the same at l.2421-2427): ok 0 -> local_125c = 1, clearmenuall, post_warning(0x954 = mcmillres
  2388 "Cutter compensation not successful"), and the pass writer is skipped (the goto LAB_18005ce2b is only taken with ok 1); the
  loop goes on with the next pass / depth / chain. post_warning (mccore 0x18001fcf0) = message_box_ok_str with caption mccoreres
  0x15e5 (ours "Warning", as every post_warning port) - a modal box per call, no repeat filter (only the testing system manager's
  hook).
- The end: FUN_180045770 -> FUN_180044d00 sets ok again from the NCI read (1 when anything was written), and `*param_5 =
  local_125c` (l.2635). bnci_ctour passes it (local_2b28) to its third argument (l.419-423); mccore's regen driver FUN_180105130
  (decomp/xformop/xform_assoc.c l.5557, 7347-7356) calls bnci_ctour(id, &ok, &flag) and, with flag set and ok 1, saves the toolpath
  (FUN_180103fb0) and returns ok 0 -> bnci_section's *ok = 0 -> ctour_toolpaths asks keepOp (l.576-579; mc1.mp4 00:34 shows the
  question with the 5.7K toolpath already there): No = DeleteListAndDB, Yes = the op as computed.

## Default tool (InitOperation, decoded 2026-12-06; X9F-6)
mccore InitOperation (decomp/mccore_ops.c l.2123-2380), after default_ops_get copied the defaults file's op (local_d7c3):
1. the op's tool slot op +0x544 (from the defaults op) looked up in the part's tools (ToolSystem vftable 0x180e600b8 slot 6
   FUN_180a9b380: slot +0x210 int -> TlID, FUN_180504ef0 on the part list +0x1c8); found -> the op keeps that tool (slot +0x118).
2. not found -> FUN_18004bcf0 (mccore 0x18004bcf0, Ghidra DecompAt this session): nothing when the part has no tools (slot +0x120 =
   FUN_180a9bec0: assembly and lathe tool id lists both empty); else a TpToolSearchParams with the tool type by opcode (contour 1,
   3, 0x12, 0x33-0x35, 0x69, 0x85: 10 then correct_mill_type (0x18052c930: ball 11 when D - tol <= 2 r, bull 19 when r > tol);
   opcode 2: 3; 0x87: 14; 0x132: 20), the defaults op's diameter (op +0x2e8) and corner radius (+0x2f0), the op's machine group, the
   part's units, tol; TlMgr::FindId (0x18073fda0, decomp/mccore_tlserialize.c l.4862) = the first part assembly matching them; none
   -> again with diameter and radius -1. Found -> assigned (slot +0x118).
3. still none and the part has tools -> the first assembly of the machine group whose tool fits (op_is_mill -> is_mill_tool,
   op_is_drill -> is_drill_tool; l.2252-2300) - ours (cui_ops.c open_params).
4. none -> op +0x544 = 0, +0x53c = -1 (l.2368-2374): no tool; OK -> mccoreres 3837.
2017 never takes a library tool here, so X9's #219 with only a drill in the part is an X9 difference. Open: the order of
TlMgr::GetAssemblies (map order), what the defaults op's +0x544 slot number matches in a part (rule 1), and the second FindId
call's radius -1 (FindId's radius test |q - 0| <= tol or |q - r| <= tol fails for -1 unless a tool stores -1).

## T1: the user's test1.mcamui - problem cases detected and reported (2026-12-06, branch test1-fixes)
The project (Handbook Volume 3 folder, saved with the 17:05 master build): block 62.3 x 69.8 extruded 50 (the extrude chains the rectangle
only), wireframe circles r 7.0696 and r 2.3508 at z 0, op 1 Contour T5 (a solid chain + a wireframe chain), op 2 Drill T12, op 3 Contour
T5 saved dirty with an edit (cui_dirty.c "D:" block) to T3 "POINT DRILL" 20 mm, depth -50, depth cuts 2, compensation left on the hole.
- Why no message: op 3's chain was the WIREFRAME circle (session entity 8, written "8:0@4,x,y,x,y"); on open entity 8 is one of op 1's
  solid-chain curves (Ent.gen, appended after the file's geometry: the four "duplicate" lines 6-9) and the @type,start,end check finds
  the circle again as entity 4 - the chain reloads (op 3's stored version computes, 218 moves). Regenerating the edit fails because the
  20 mm tool's offset inside the 14.14 mm hole is empty in every pass (ccomp_pock_from_ctour ok 0): `any` stayed 0 and the contour
  returned "no usable chains"; the front end showed CamOp.ccomp_fail's boxes only after a SUCCESSFUL generation, and the dirty-edit
  regeneration path (cui_dirty.c regen_finish, from_edit) never showed them at all.
- Fixed (decoded): FUN_18005b340 posts mcmillres 2388 while it computes (decomp/mcmill_ctour.c l.1831-1837 / 2421-2427), whatever the
  op's result, so the boxes now come before a failure too: cui_ops.c gen_end (new op / edited op OK), cui_dirty.c regen_finish (in place
  and with a dirty edit: Regenerate, Regenerate dirty, after reopening a project), camop_regen. With every pass skipped the op's error is
  the same text (nothing written -> FUN_180044d00's ok 0). One box per failed pass at the FIRST depth only when FUN_18005b340 computes one
  depth (no tapered walls FUN_180056a70, no per-depth entry / exit FUN_1801bfd20, no tabs op +0x1318: n_depth_cuts = 1, l.1530-1539;
  the depths are FUN_180045770's copies) - ours had counted every depth (test1: 25 boxes, now 1).
- Fixed (ours, .mcamui): an op whose references do not resolve on open was dropped (cam_load_ops_ord `bad`; cui_doc.c showed only "N of M operation(s) ... were dropped", and the op was gone at the next save); it is now kept,
  dirty, not computed, its unresolved lines kept and saved back (CamOp.lost; old projects load as before). A solid chain "S<idn>" whose
  solid is gone counted as an empty chain and lost its S on save - now the same. The failure label used the op comment ("": no usable
  chains) - now cam_op_label.
- Drill tool in a Contour: no Mastercam check (T1-1 answered: none, as Mastercam). Missing geometry at regenerate: Mastercam's message NOT
  DECODED; T1-2 / T1-3 answered: our labelled boxes ("apprenticeCAM: ...") - cui_ops.c gen_report for every failure with no decoded message
  (all regeneration paths), cui_doc.c at project open listing the ops with references not found.
- Checked offscreen (op scenes t1_ccomp_new / t1_ccomp_sld / t1_ccomp_edit): new Contour on the wireframe hole and on the solid's hole
  edge (Solids mode, z 50) with the 20 mm point drill - one Warning box, the dialog stays open (X9F-2); an op made with a 10 mm flat
  (fits), edited to the drill: OK = dirty, Regenerate dirty = one box, op stays dirty; saved, reopened, Regenerate dirty = one box. A
  copy of test1: Regenerate dirty = one box (was none). Solid chains save as "L ... G" lines and reload / regenerate.
- Also ported (same FUN_18005b340, decoded): the boxes on Edit Common Parameters, Paste, Tool Manager Renumber and the preview (once at
  the preview; its OK commit does not repeat them). Open: a solid-chained contour (scene above with a 10 mm flat)
  gave 188 moves before the save and 190 after reopening - cause not found (the G line precision %.10g / %.12g is a suspect).
2017 never takes a library tool here, so X9's #219 with only a drill in the part is an X9 difference.
**Open items decoded and rules 1 + 2 ported (2026-12-06, branch deftool, X9F-6 (b)): formats/default_tool.md.** In short: the slot
InitOperation looks up is the one default_ops_get left in op +0x544 - the slot of the part tool equal to the defaults op's tool
(TlMgr::FindId(op_tool_info)), else the part's lowest free slot - so rule 1 = "the part tool equal to the defaults op's tool";
GetAssemblies returns the assemblies in TlID::operator< order of their IDs (every search, rule 3 too); the retry's radius -1
passes only a tool whose corner radius is within tol of -1 (|q - 0| < tol or |q - r| < tol, asm 0x18073ffb4), so it finds nothing
in practice.
