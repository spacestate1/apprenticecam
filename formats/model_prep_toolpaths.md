# Model Prep / Remove History on a solid that toolpaths use (Mastercam 2017, mcgeomsld.dll)

Decoded 2026-12-06 (branch sld-tprepoint) for the user's report: Model Prep > Modify Feature on an extruded solid with a Contour and a
Drill on it ended in "NOT PORTED: the solid has toolpaths (Mastercam re-points them to the new faces, FUN_1801fe830); history not removed".
Sources (Ghidra, project ~/mastercam-re/ghidra_sld, image base 0x180000000):
- ~/mastercam-re/work/modelprep/mp_d3.c / mp_d4.c / mp_d5.c / r_blend.c (earlier dumps): FUN_1800fa860, FUN_1801fe830, FUN_1801fd1e0,
  FUN_1801fc630, FUN_1801fe3b0, FUN_1801fc000, FUN_1801ff9f0, FUN_1801fd580, FUN_1801ff1b0, FUN_1801fc660, FUN_1801fe5a0, FUN_1801fc1a0,
  FUN_1801ec0a0, FUN_1801ec350 (collected in one file: the scratch copy fns.c, same text);
- ~/mastercam-re/work/tprepoint/d1.c: sld_remove_history_trace, FUN_1801fd1b0, FUN_1801fda90, FUN_1801fdf20, FUN_1801fe670,
  FUN_1801ff5b0, FUN_1801fd730, FUN_180267ed0, FUN_1801fc610, FUN_1801febb0, FUN_1801fd5f0, FUN_1800ff360 (Modify Feature's apply);
- d2.c: FUN_180290170, FUN_1801fccd0, FUN_1800fbc60, FUN_18028e490, FUN_1801fd730, FUN_1801fc000, FUN_18028c700, FUN_1801e4960;
- d3.c: FUN_1801fdd70, FUN_1801fce90, FUN_1801fcd60, FUN_180274240, FUN_180274010, FUN_180274470, FUN_180274770, FUN_180274c20;
- c2.txt (callers), vt1.txt (vtables SldToolPOp 0x18030ccc8, McSldEntOp 0x18030a238, SolidsTpInputTracker 0x1802db7a8);
- mccore (~/mastercam-re/ghidra_core): k1.c FUN_180040410 / FUN_180041300 / FUN_180042c00; decomp/align/geo_core_b.c delete_assoc_tp /
  delete_ent_assoc; decomp/surftrim/trim_surf_closure.c DeleteToolpathEntities.
Port: viewer/core_ui/cui_tprepoint.c (with cui_modelprep.c and cui_sldchain.c's face / edge helpers). TPR-1..TPR-9 answered
(formats/user_decisions.md, 2026-12-06).

## 1. The tracker (SolidsTpInputTracker, ctor FUN_1801fba70, 0x90 bytes)
In Mastercam a toolpath that uses a solid's faces or edges also has an op in the solid's history: an SldToolPOp (type 0x18; formats/
solid_history.md 2, sldtoolp.h). The tracker is a vector (+8 / +0x10 / +0x18) of 0x38-byte entries and an IDArray at +0x20.
`FUN_1801fd1e0(tracker, solid, collect)` (mp_d5.c) clears it and, for every op i >= 1 of the solid's ops file that
`mc_opType_is_toolpath`, adds one entry:

| entry | value |
|---|---|
| +0 | the solid (DB_LIST_ENT) |
| +8 | the op's index i |
| +0xc | its link: vtable 0x148 = FUN_18028e490 -> op+0xf4 (the TP record's +0x9a) |
| +0x10 | the op's dirty byte op+9 != 0 |
| +0x11 | "affected" (set by FUN_1801fc1a0, below), 0 |
| +0x12 | whole body: FUN_1801fdf20 sets it from vtable 0x80 (McSldEntOp +0x90, FUN_180274c20) |
| +0x13 | 1 when every op after i is a toolpath op too (the while loop over i + 1 ..) - "trailing" |
| +0x14 | the body tag the entry belongs to (FUN_1801fe3b0 / FUN_1801fe670 set the copy's) |
| +0x18 / +0x28 | ordered sets keyed by face / edge tags (node +0x1c), with +0x20 identifier / +0x24 new tag |

With collect = 1 (every caller) FUN_1801fdf20 fills the sets unless the entry is a whole body: the op's face list (FUN_180274240: op+0x94
entries), its edge list (FUN_180274010: op+0xa8), its loop inputs (FUN_180274470, 0xc bytes each: edge, sense, end edge - with
`ps_get_loop_from_edge` + FUN_1800bf420 every edge of the loop, else the edge and the end edge) and FUN_180274770's 0x40-byte entries
(first int = an edge); for type 0x18 also FUN_1801fdd70: the edges (+0x18) of each chain object's 0xc0-byte entries (FUN_18028da40 /
FUN_180278860).

## 2. Remove History with toolpaths (FUN_1800fa860; sld_remove_history_trace 0x1800fa830 is a thunk to it)
Callers: sld_remove_history_array 0x1800fa750 (the Remove History command, sld 808 / 809) and FUN_1801ec350 (dialog 1428 "Solids history
detected" -> "Remove history", every editing Model Prep app's pre-check, formats/model_prep.md 1).
1. `get_ent_from_eptr`; only a SOLID_ID (0x10000) not rolled back (ent +0x70 bit 4).
2. `local_5483 = FUN_1801fd1e0(tracker, solid, 1)` - the solid has toolpath ops.
3. `FUN_1801fc630`: some entry has +0x13 == 0 (a toolpath op followed by other history ops). Then, when both caller flags are set,
   `message_box_yes_no(0x3d7 = 983, 0x3d6 = 982, 3)` in the mcgeomsldres module: 983 "Some toolpaths will require geometry re-selection\n
   Would you like to proceed with the history removal?", caption 982 "Remove solid history". No: the second flag is cleared and nothing is
   done; the first flag is cleared either way (asked once per loop). With the flag already 0 the stored answer is used.
4. `PK_ENTITY_copy_2(body, {1, 0x1010101, track {0x138c faces, 0x138a edges}, 2})` with tracking; the caller's face / edge lists
   (param_3 / param_4: the picks of the Model Prep command waiting) are mapped to the copy's identifiers (PK_ENTITY_ask_identifier).
5. With toolpaths: `FUN_1801fe3b0(tracker, tracking, copy)` - per entry and per tracked face / edge, FUN_1801fe670 finds the tracking
   record whose original is that tag and stores the copy's identifier and tag (+0x20 / +0x24) and sets +0x14 to the copy's body.
6. `UndoSolidRemoveHistTransStart`; `sld_convert_tags_to_mc_ents(1, &copy, 1.0, 1, 0, 0)` (the brick through the import path),
   `sld_get_last_solid_added`, the attributes copied from the old entity (colour / level / +0x2a..+0x40 bytes, the 0xff-byte description),
   `rewrite_ent`, `idnSwap(old, new)` - the new solid takes the old entity id.
7. With toolpaths: `FUN_1801fe830(tracker, new solid, new body's part tag, copy)` (below), then HistDlg_removeSolid /
   mc_readd_solid_to_dialog.
8. Nothing added: UndoTransTerminate, the old solid drawn again, the copy deleted. Else `delete_ent(old)` and UndoTransCommit.
9. The caller's face / edge lists are rebuilt on the copy (PK_PART_find_entity_by_ident).
No regeneration, no list_op_check_ent: **Remove History marks no operation dirty.**

### 2.1 FUN_1801fe830 (re-point)
Per tracker entry of the old body (+0x14 == the old body):
- +0x13 == 0 (not trailing): FUN_1801fc000(list, ops file, index, link, solid, type 1).
- trailing: the op is copied into the new solid's ops file (`FUN_180268570(new ops, op, &new id, 1)`), its link re-read (vtable 0x148),
  `FUN_1801ff9f0(tracker, new op)` maps its lists: every face id (op+0x94 list, FUN_180275970), edge id (FUN_1802757d0), loop input
  (FUN_180275af0: both edges) and 0x40 entry (FUN_180275ce0) through the tracker's identifier -> `PK_PART_find_entity_by_ident` on the new
  part; **an id not found is written as 0**; for type 0x18 FUN_1801ff5b0, 0x1b FUN_1801febb0 do the same for their own lists. The op's
  +0x18 = the new solid, FUN_1801fd580 (type 0x18 -> FUN_1801fd730: GetToolPSurfSelections / the chain lists stored again).
  Then (last argument 0, FUN_1800fa860's call) `FUN_1801ff1b0(tracker, old ent, new ent, old link, new link)`: every TP record
  (get_ent_assoc) of the old solid with the old link - assoc kind 4 (+0x18ee link), 7 (+0x18ec), 0x1b / 0x1c (+0x1d0 link, +0x1a0
  second eptr), 0x27 (+0x18f0) - gets the new solid's eptr (+0x20) / id (+0x34) and the new link, tp_inc_tpref old -1 / new +1,
  rewrite_ent_assoc; and every op_is_solid_ctrl operation (TpPartOpList) of kind 0x68 / 0x88 / 0x89 naming the old solid and link is
  rewritten the same way (UpdateListAndDB). Then sld_refresh_solid_tree_item and FUN_1801fc000(..., type 0) (the old op leaves the old
  history). Remove Faces (FUN_18002ff10) and the Move/Copy app (FUN_1801ee140) call it with the last argument 1: `tp_update_assoc_ptr_single`.
- FUN_1801fc660: per collected op, type 1 / 2 -> `delete_assoc_tp(toolpath op entity, link)` (mccore: the op's TP records of that
  solid and link deleted through DeleteToolpathEntities -> delete_ent_assoc -> kind 4: FUN_180040410 = delete_ent of the record);
  type 0 / 2 -> `FUN_180267ed0(ops file, ids)` removes the SldToolPOps from the history (its own message 284 for id 0; with ops that are
  not toolpaths among them it rolls the history position back and sets dirty).

## 3. An edit with toolpaths (FUN_1801ec0a0 and its callers)
Every committing app (callers of FUN_1801ec0a0, c2.txt: Modify Fillet FUN_1800fc8c0, Modify Feature FUN_1800ff360, Remove Fillets
FUN_180101160, Push/Pull FUN_1801e4960, Move FUN_1801edf00, Split Face FUN_1801f5360, Simplify FUN_1801f9150, Optimize FUN_18025f2e0,
Repair Small Faces FUN_180294570) does, around its kernel call (Modify Feature, d1.c FUN_1800ff360 param_2 == 1 "Remove"):
1. `FUN_1801fd1e0(tracker, solid, 1)` and `FUN_1801fe5a0`: PK_BB_create with edge (0x138a) / face (0x138c) classes in six event slots,
   PK_BB_set_status(.., 0x38a6) - a bulletin board on.
2. The kernel call (Modify Feature: FUN_1800ffb70 = PK_FACE_delete_2 ...). Failure: nothing more.
3. `FUN_1801fc1a0(tracker)`: PK_BB_output_events once; per entry with +0x10 == 0 (the SldToolPOp not dirty) and +0x11 == 0: affected
   (+0x11 = 1) when the entry is a whole body (+0x12) and any event is of an edge or face class, or an event's entity tag is in the
   entry's face set (class 0x138c) or edge set (0x138a). Returns 1 when every such entry is affected (or there are none); the board is
   switched off (FUN_1801fc610: PK_BB_set_status(1, 0x38a5)).
4. Returned 0 -> a shared copy of the tracker (FUN_1800fbc60) is passed on, returned 1 -> none. `FUN_1801ec0a0(app, &body, &tracker, 0)`:
   FUN_1800691b0 (mustBeBrick), FUN_18026c690, FUN_180069020 (the body renamed: every edge kind 0, face kind 0x34); for every toolpath op
   i >= 1: vtable 8 (mode 2 - the pick links), then with a tracker: link = vtable 0x148 and `FUN_1801fd1b0(tracker, solid, link)` (the
   entry's +0x11, 1 when there is no entry) == 0 -> vtable 0x1b0 = FUN_180290170: **op+0x16c = 0**. FUN_18026df90; with a tracker
   `FUN_1801fda90`: each entry whose op `FUN_1801fccd0` rejects goes (FUN_1801fc000 type 2 -> FUN_1801fc660: delete_assoc_tp + removed
   from the history). FUN_1801fccd0 -> FUN_1801fce90 for 0x18: kind 0 (surfaces) kept while GetToolPSurfSelections (FUN_18028e300) still
   returns a face; kind 2 while an entry of vtable 0x178's list is non-zero; kind 1 (chains) by FUN_18028e010's lists (its fields NOT
   DECODED). Then `sld_regen_solid(solid, 1)`.
5. The regeneration (formats/solid_history.md 10.1 / 10.6): each SldToolPOp's regenerate FUN_18028f030 shows sld 307 "Toolpath input
   edge(s)/face(s) not found." (caption 201) for picks that no longer resolve and sets op+9; with op+0x16c set it calls
   `list_op_check_ent(solid, eptr, link)`, which for a SOLID_ID marks **every** op with a TP record of the solid dirty (op +0x94).
So: no affected entry -> no op dirty; one affected entry -> every op on the solid dirty; an entry whose inputs are all gone loses its TP
records of the solid before the regeneration (so that op is not among them).
Only the toolpath ops in the solid's history are tracked: ops on other geometry (wireframe chains, drill points) are never touched.

## 4. The port (cui_tprepoint.c)
- The entries are the ops of this session that use the solid (CamOp and its pending edit): drive / check references (CamRef, cls
  TP_ECLS_SOLID: the part solid's index or the session body), their picked faces (CamRefFace) and solid chains (Chain.src_solid).
- Before the change (tpr_begin = FUN_1801fd1e0): the users and, per picked face, a signature of the face in the list the picks index
  (cui_sldchain.c sld_set_face_sig: area, centroid, box, loops, fins from the face's triangles).
- Remove History (mp_remove_history_part / _body, tpr_commit(k, 1) = FUN_1801fe830): references -> the new part solid (index k, no
  session body, link 0), picked faces -> the new solid's face with the same loops / fins and the nearest centroid (the copy's tracking),
  solid chains' src_solid -> k + 1. Nothing dirty (2). The yes / no 983 is not reached (TPR-1).
- An edit (mp_ok -> mp_replace -> tpr_commit(k, 0) = FUN_1801fc1a0 + FUN_1801ec0a0): a picked face is unaffected when the new body has the
  same face (same loops / fins, area within 1e-6, centroid and box within chain_tol) - ours for "no board event on it" (TPR-2); a planar
  face whose plane is still a face of the new body (the nearest such face) is affected but kept (its pick still resolves); a solid
  chain is unaffected when each of its curves still lies on an edge of the new body (sld_set_find_edge, chain_tol); a whole-body
  reference is always affected. Picks found again take the new face index; picks not found are dropped and sld 307 is shown (caption
  201) once; a reference whose picks are all gone (and not whole) is removed (FUN_1801fce90 / delete_assoc_tp). Any affected op -> every op
  using the new solid dirty (dirty_solid_users(0, k, 1) = list_op_check_ent's rule).
- Undo / redo of the Model Prep step (U_MODELPREP, URec.idx = the record) put the references / faces / chains back (tpr_undo); dirty
  marks stay (Mastercam's undo is a solid transaction; what it does to op +0x94 is NOT DECODED).
- Refused before 2026-12-06 (TPR-5): a part solid whose stored history holds SldToolPOps. Ported since: section 6.

## 5. NOT DECODED
- Which PK_BB event types the six slots of FUN_1801fe5a0's PK_BB_sf_t switch on (the PK header's field order); ours treats "changed or
  gone" as an event (TPR-2).
- What the solid chain's regenerate does with an edge that is gone (formats/solid_history.md 10.6: NOT PORTED there too).
- Where Mastercam puts a feature op added after an SldToolPOp (FUN_180267170) - so whether a session solid's toolpath op is "trailing".
- The SldChgAtPt objects' file form (SldToolPOp +0x158, 0xc0 bytes in memory, the edge at +0x18 tracked by FUN_1801fdd70; FUN_180278860
  copies them): no corpus op has one (sldtoolp.c reads the count and refuses a non-zero entry).
- What `mark_op_dependents` (FUN_180041300's param_3, the last record of an op) does to the ops after it.

## 6. The solid's own SldToolPOps (TPR-5, 2026-12-06)
Corpus: BRACKET4 / bracket4-dashed (op 7: kind 2 "solid points", link 1, two +0xe0 entries; stored op 19 Drill has kind 0x1b TP records
naming the solid with +0x2c8 = 1), buckle-v6..v8 (kind 1 chains: one face, orders [4]; op 31's kind 7 records, +0x9c = 2), the CAD-files
parts (kind 0 surfaces). Before this, Model Prep on such a solid was refused (mp_part_b4_tp).

### 6.1 What Mastercam does (section 2.1, decoded from mcgeomsld)
- FUN_180268570(new ops, op, &id, 1): the op is copied into the new solid's history at the history position, **its link kept** (param_4 = 1
  re-reads vtable 0x148), the history's ids renumbered (FUN_1802654e0).
- FUN_1801ff9f0(tracker, op): a whole-body entry (+0x90) returns at once (the lists are kept). Else every tag of the face / edge / loop /
  +0xe0 lists goes through the tracker (the copy's identifier, PK_PART_find_entity_by_ident); a tag not found is 0. The list setters
  (d5.c) store per entity `FUN_180049740(tag)` (the entity's record id) and `ps_get_bbox_center(tag)`:
  FUN_180275980 faces (+0x94: id 8, point 0x18), FUN_1802757e0 edges (+0xa8), FUN_180275af0 loop inputs (+0xd0, 0x48 bytes: +0 the
  edge's id, +8 its centre, +0x20 / +0x21 two flags, +0x28 the end edge's id, +0x30 its centre), FUN_180275ce0 the +0xe0 list (0x60
  bytes: +0 an edge id, +8 its centre, the rest copied).
- FUN_1801ff1b0: the TP records of the old solid with the old link get the new solid's eptr / id (+0x80 / +0x6c; kinds 0x1b / 0x1c also
  +0xd0 / +0xc8) and the new link (kind 4 +0x9a, kind 7 +0x9c, 0x1b / 0x1c +0x2c8, 0x27 +0x98); solid-control ops 0x68 / 0x88 / 0x89 too.
  `idnSwap(old, new)`: the new solid keeps the old one's id.
- The brick's record ids: FUN_180069020 renames the copy - every edge kind 0, every face kind 0x34 (the SldBodyOp's records), so an id is
  the brick's own record of that edge / face.
- An edit later (section 3): the moved op is an entry like any other; FUN_1801fce90 decides whether it lives (kind 0: a face left; kind 1:
  a face, edge or loop left - FUN_18028e010, below; kind 2: an +0xe0 entry with a non-zero first int); a dead one goes with its TP records
  (FUN_1801fc660: delete_assoc_tp + FUN_180267ed0).

### 6.2 FUN_18028e010 (GetToolPChainSelections, kind 1; d4.c) - TPR-4's decode
- Asserts +0xf8 == +0x94 (one order byte per face), +0x108 == +0xa8 (per edge), +0x118 == +0xd0 + +0x94 + +0xa8 (one order short per
  face, edge and loop: sld_removeOrderAt's types 4 / 2 / 8).
- Returns the faces (FUN_180274240), edges (FUN_180274010), loop inputs (FUN_180274470: 0xc bytes, edge tag, sense, end edge tag), the
  per-face / per-edge bytes (FUN_18028dbc0 / FUN_18028dad0), the orders (FUN_18028dde0), FUN_18028db40, the names (FUN_18028dd50),
  FUN_18028dcb0 and the SldChgAtPt pointers (+0x158 / +0x160, FUN_18028da40).
- Then drops every face / edge whose tag is 0 and every loop input whose first int (its edge) is 0, with their orders
  (sld_removeOrderAt). So a solid chain's SldToolPOp tracks: its faces, its edges, the edges of its loop inputs (the tracker adds every
  edge of the loop, FUN_1801fdf20 with ps_get_loop_from_edge) and the SldChgAtPt edges (FUN_1801fdd70). It lives while any face, edge or
  loop is left.

### 6.3 TPR-6's decode: a dropped op is dirty
delete_assoc_tp (decomp/align/geo_core_b.c l.512-596) -> DeleteToolpathEntities (decomp/surftrim/trim_surf_closure.c l.27959) ->
delete_ent_assoc per record: a TP record (+0x2c == 2; measured: the test cube's Raster record 0x4000 / +0x2c 2 / kind 4) ->
FUN_180041300(rec, 0, last) (decomp/surftrim/core_ext.c l.26603): the op is read (DatabaseRetrieve into an ent, op at +0x68), its +0xfc
and +0x15a set - **op +0x94 (dirty) and +0xf2** - the record count decremented, kind 4 of a solid: `sld_delete_toolp(solid, +0x9a)`,
UpdateListAndDB, delete_ent of the record. (FUN_180040410, noted before, is delete_ent_assoc's +0x2c == 4 case, not the TP records'.)
mcgeomsld imports neither validate_toolpath nor perform_tp_cleanup. So the op whose inputs are all gone **is marked dirty** (TPR-6 (c)).

### 6.4 The port
- sldtoolp.c `sldtoolp_slots`: the file offsets of every id / centre of a stored SldToolPOp (faces list 0, edges 1, loop inputs 2 - both
  edges -, +0xe0 entries 3), whole, kind, link and the McOperation base's eptr / op id. -1 when the bytes do not parse (SldChgAtPt
  objects present, version < 0x19).
- cui_tprepoint.c bm_collect (tpr_blocked / tpr_begin): the trailing 0x18 ops of the part solid (refused: a toolpath op followed by other
  ops - TPR-1 -, FBM / lathe ops 0x1b / 0x1c, a history that does not replay, an id with no counterpart on the copy) and the ones an earlier
  step moved to it. Each id is named through the replay (sld_names_of_id_pt + sld_names_center: the record's entity, FUN_180269310's box
  centre rule) and fingerprinted (ent_sig).
- tpr_commit -> bm_commit: Remove History maps every entity to the brick's entity at the same box centre (TPR-3); an edit keeps an entity
  that is unchanged, keeps a changed planar face on the same plane (affected), loses the others (id 0, sld 307) - TPR-2; FUN_1801fce90's
  rule drops an op with nothing left. The ops stay as their bytes plus their entities (TopExp order on the brick) in tpm, with undo / redo
  (TprTx) and the project (TPMOVE / TPS / TPH lines).
- An edit marks dirty: the session ops on the solid and every stored op with a TP record of the solid (dirty_stored; its regenerated copy
  too, CAM_DIRTY_PARAMS), dropped ones included (6.3); a session op whose reference is removed for no picks left is dirty too (6.3).
- The save (cui_sldsave.c add_imported -> mcam_saveops.c): the brick's body op, then each moved op's bytes with its ids = the brick's
  records (0x10000000 + 0x30 x record, edges first then faces as the body op writes them) and centres (ocs_sub_center), id 0 for an
  entity gone; the base's eptr / op id / version patched to the new solid. The TP records naming the old solid and a moved op's link get
  the brick's eptr / id (FUN_1801ff1b0); a dropped op's records are not written (delete_assoc_tp). Ours: the new solid gets a new id (MP-2),
  not the old one (idnSwap).
- An edit of a brick whose moved op has loop inputs is refused (the loop's other edges: ps_get_loop_from_edge, not found here); Remove
  History alone carries them.
- Regenerating a stored op in the session after its solid was replaced: 6.5 (TPR-7).
- The body op's own copy of the brick (ocs_xt_ex with CNC/mcEntinfoPtr) numbers its node_ids as the solid's XT does (the entinfo
  attribute nodes last, occt_xt.cpp): sld_names.cpp brick_faces matches the copy's faces to the solid's by FACE node_id (both are
  transmits of one body in Mastercam); before, the attributes shifted the ids and a picked face of a brick made here did not resolve
  after reopening.
- The Solids manager rows of the brick: 6.6 (TPR-8).
- Scenes (tools/tests/solid_scenes.txt tpr_*): bracket4-dashed Remove History -> export -> reopen: Body + Toolpath (edge records
  66 / 69), drill op 19's kind 0x1b records name the new solid, nothing dirty (tpr_bracket4_rt); buckle-v8 solid 7 (kind 1, one face):
  the brick's Toolpath op, op 31's kind 7 records (+0x9c link 2) name the new solid (tpr_buckle8_stored); the test cube's Raster on a
  stored op: face 0 -> brick face 2, its record names the new solid, it regenerates after reopening (tpr_part_stored_rt); a push of the
  top face dirties it (tpr_part_stored_push); a push of its own face drops the moved op (sld 307), the op is dirty, the brick is saved
  with no Toolpath op (tpr_part_stored_gone); the project keeps the moved op (TPMOVE, tpr_part_stored_proj).

### 6.5 A stored op's regenerate after Model Prep in the session (TPR-7, 2026-12-07)
Mastercam: FUN_1801ff1b0 has re-pointed the op's TP records to the brick and its link (6.1), so the regenerate (bnci_surface ->
GetToolPSurfSelections FUN_18028e300 on the moved SldToolPOp) finds the faces on the brick. Here the stored records keep naming the
replaced solid until the save (mcam_saveops.c tp_repoint), so cam3d_rough.c c3_mesh_refs asks core_ui for the moved op
(sldtoolp.h sldtoolp_moved, answered by cui_tprepoint.c tpr_moved_hook: the TP record's solid by its id = the op's from_idn, the link):
the reference becomes the brick, a whole body takes the op's +0x148 type (0 drive, 4 check, 0x20 gouge), picked faces take the moved
op's faces still found (GetToolPSurfSelections drops id 0) with their +0x14c types. A brick made here (Solid.brep) meshes its picked
faces from its BRep (occt_brep_drive_faces, TopExp order, model units) - the same path serves a pick made here on such a brick, which was
refused before. Scenes tpr_part_stored_regen (stored Raster, Remove History, a push of the top face: dirty, regenerated, clean) and
tpr_cube_face_regen (an op made here on a face of the brick).

### 6.6 The Solids manager rows of a brick made here (TPR-8, 2026-12-07)
Mastercam: FUN_1800fa860 makes the brick through sld_convert_tags_to_mc_ents (ps_import_solid: an SldBodyOp first, formats/
solid_import_save.md), FUN_1801fe830 copies the toolpath ops into its history and mc_readd_solid_to_dialog shows the solid with its ops.
Here a brick made here (an import or a Model Prep result: Solid.brep, no stored history) lists "Body", one "Toolpath" per moved op still in
its history (not dropped) and Stop Op (cui_extrude.c sm_brick_nrows / sm_brick_text / sm_brick_icon; Qt managers.cpp row kind 6, no
edit: the right-click menu is the solid's). Scenes' smrows show them (row brick); the mp_* scenes with a brick gained the Body row.
