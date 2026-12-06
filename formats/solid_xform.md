# Transform of a solid, and Modify on part solids (sld-xform-edit, 2026-12-03)

User request 2026-12-03 (modeling gap inventory): (1) the Transform commands on solids; (2) Fillet / Chamfer / ... on solids read from a part, after
porting the missing history replays. Sources: mccore `xform_store_ent` 0x1808da2e0 (decomp/xform/mccore_xform.c l.990-1180), mcgeomsld
(Ghidra ~/mastercam-re/ghidra_sld; dumps ~/mastercam-re/work/sld_xform/x1.c .. x4.c, ~/mastercam-re/work/occt/plan/sld_core.c).
Code: viewer/core_ui/cui_sldxform.c, cui_xform.c (xf_make), cui_sldsave.c (add_xformed), mcam_saveops.c, cui_doc.c (XFSOLID), sld_names.cpp,
cui_pedit.c / cui_fillet.c (new op on a part solid).

## 1. xform_store_ent, class 0x10000 (mccore 0x1808da2e0)
- `is_selected_solid_dependent_on_curve(eptr, 2)` (mcgeomsld 0x1800a46e0): a selected curve that a selected solid's history uses (FUN_1800a6ed0 ->
  FUN_1800a0780: its chain entities) is skipped - the solid's copy makes its own copy of it.
- `XfScaleFromMatrix` (0x1808e1040) only for xform_type 2: a NON-uniform scale (diagonal norms differ by > 1e-8). Then `mc_is_entity_a_brick` (one op of
  type 0xe): a brick is transformed as below; a history solid asks `message_box_yes_no` 5318 "The Copy of the Solid will have no History. Continue?"
  (copy) / 5317 "Solid History will be lost. Continue?" (move), caption 5261, once per command (DAT_18143d604 == 1; later copies reuse DAT_18143d6a9);
  Yes: `sld_make_brick_copy` 0x1800bf4f0 (PK_ENTITY_copy + sld_convert_tags_to_mc_ents) is transformed and that brick copy deleted.
- Otherwise `sld_xform_solid(ent, xform_type, M, keep = DAT_18143d6e8 (1 when 0x18142caf8 != 0), p5 = p6 = (moving DAT_18143d6a8 && first copy
  DAT_18143d604 == 1), p7 = moving, p8 = DAT_18143da6e, p9)` (CallContext 0x1808dad4c). xform_type: 0 mirror, 1 rotate, 2 scale, 3 translate.

## 2. sld_xform_solid (mcgeomsld 0x1800d04c0)
- Needs a solid (0x10000, +0x70 bit 4 clear = not a Boolean tool) with an ops file. Keeps the description (+0xb8; empty: mcgeomsldres string 0x310 = 784
  "solid " with its space), colour, level, attributes, idn and the association fields.
- `sld_copy_solid(eptr, &copy, 1, p5, p6, p9)` (0x1800b1fa0): the tool solids of Boolean / Pattern ops copied first (recursively, vfunc 0x130); a new
  solid (`sld_solid_from_tag(0)`), its ops cloned (FUN_180267be0); with param_3 = 1 each op whose vfunc 0xe8 says so gets its entities duplicated
  (FUN_1802637d0): chain ops `McChainOp::duplicateChains` FUN_180270e20 (each chain entity a NEW DB entity, store_ent; one map old -> new per copy, so a
  shared entity is copied once), the revolve axis FUN_1802882a0, the sweep path FUN_18028a590, the trim FUN_180290e20. Not a first Move copy
  (param_4 = 0): `sld_delete_all_toolp` (the toolpath ops dropped) and HistDlg_removeSolid. `sld_regen_solid(copy, 1)`.
- p7 (Move): the original gets +0x70 |= 0x20 (then deleted as every moved original).
- `FUN_1800d0240(copy's ops, type, M, keep)`: Boolean / Pattern tool solids first (backwards), then each op forward: op+8 = keep; types 0x19 / 0x1a
  (FUN_1800985b0) vtable +0x100 (slot 32), the others +0x108 (slot 33).
- Then: +0x70 |= 1, sld_del_lists; attributes = main colour / level / attributes when !keep, else the original's; p6: the idn kept (unless
  xform_lets_swap) with the association count / fields; the description written; xform_swap_idn when xform_lets_swap; the regen (DAT_1803da902 /
  DAT_1803da901 = 1, ops+0xb4 = 0 around sld_regen_solid); HistDlg_removeSolid + mc_readd_solid_to_dialog.

### 2.1 The op transform slots (s = the largest row norm of the 3 x 3 part; "picks" = McSldEntOp vfunc 0xd0 FUN_180276200: list A / B points and the
0x48 / 0x60 records' points through xform_pt). Every slot sets op+9 = 1, FUN_18026c590(ops, 1, 0) and HistDlg_setOpFlags.

| op | slot | what changes |
|---|---|---|
| Extrude 0-2 | FUN_18027cf20 | P+0x18 dist x s, P+0x20 vector (xform_vect); thin (P+0x50): P+0x60 x s for directions 1 / 2, P+0x58 for 0 / 2; mirror + thin: P+0x69 toggled and the flags of vfunc 0x1f0 / 0x1e8 flipped (**which flags NOT DECODED**); chain entities in place (FUN_180273750, main attributes when !op+8); trim points (FUN_18027ca90); per chain data: direction (vect), origin (pt), normal / x axis (vect + unit) |
| Revolve 3-5 | FUN_180289920 | the axis line (FUN_1802897d0); mirror: RP+0x30 toggled; thin (RP+0x38): RP+0x48 / +0x40 x s by RP+0x3c; mirror + thin: RP+0x50 + the vfunc 0x1f0 flags (**NOT DECODED**); chains |
| Fillet 9 | FUN_180281e20 | picks (FUN_180281b60); mirror + constant + mitered (FP+0x14): lists A, B and the op+0xc0 bytes reversed; FP+8 radius x s; variable items' radii (+0x30) x s |
| Chamfer 10 | FUN_1802784d0 | picks; FP+8 x s; FP+0x10 x s when type 1 |
| Shell 0x14 | FUN_18028a2e0 | direction FP+0xc: 1 / 2 -> FP+0x18 x s, 0 / 2 -> FP+0x10 x s; picks |
| Thicken 0x1d | FUN_18028c5e0 | FP+8, FP+0x10 x s |
| FXF 0x1e | FUN_180282c70 | picks, the help point, width +0x10 and radius +8 x s |
| Loft | FUN_180283840 | chains only |
| Primitive 0xf-0x13 | FUN_180287c20 | block / cone: +0x68 +0x70 +0x78 x s; cylinder / torus: +0x68 +0x70; origin +8; vectors +0x20 +0x38 +0x50 (unit); sphere: +0x20 x s, origin, vectors +0x28 +0x40 +0x58 |
| Draft 0x19 | FUN_18027a9d0 (slot 32) | TP+0x10 direction (unit), +0x28 point, +0x40 normal (unit), +0x58 x axis (unit); type 1 associated to a plane: FindInUpdatedPlanesArray / FUN_180264130; picks |
| Trim 0x1a | FUN_1802923b0 (slot 32) | type 1: point +8, normal +0x20 (unit), the plane association as Draft's; type 2 surface FUN_1802928c0, type 3 sheet FUN_180292750; picks |
| Body 0xe | FUN_18026ff00 | `sld_xform_changing_scale` set: nothing; else PK_BODY_transform of the op's body copy (FUN_18026eab0 the PK_TRANSF) |
| Pattern 0x1f | FUN_180285700 | matrix compositions by pattern type (**not read through**) |
| Base / ToolP / Boolean / Drill | FUN_180266b00 | returns 0 (nothing) |
| Sweep 6-8 | ? | SldSweepOpV8's slot 33 **not dumped** |

## 3. The port (cui_sldxform.c sxf_solid; cui_xform.c xf_make)
- Selection: the selected part solids (sld_sel_is) are taken with the entities (not for Stretch); the curves they depend on are dropped from the list
  (section 1). Each copy k: `sxf_solid` - the stored history read (sld_op_read), toolpath ops dropped (Copy) or refused (Move: their re-link
  mc_op_modify_entity_selective is NOT PORTED), chain entities and the revolve axis copied through the command's own entity transform (xf_ent_m, the
  attributes as FUN_180273750) and referenced as MCAM_EPTR_TOKEN, the slots above applied, the McEptr records re-pointed (entity refs -> the copies,
  record ids / refs / picks / n3 -> the copy's id range, **SXE-2**), the block written (sld_opsfile_write) and replayed with the strict name check
  (sld_names.cpp, as an edited part solid): it must give each op's names exactly as the copied records (FUN_1802645c0 keeps them). The result is a
  new F.solids entry (Solid.xnew): XT = the replayed body, ops_raw = the tokenised history; level / colour = the original's (keep) or the
  command's. Move: the original deleted (sld_part_delete) in the same undo step (URec.xs / sl).
- Save: cui_sldsave.c add_xformed -> SldNew (the history replayed again for the body; the ops with tokens, resolved by mcam_saveops.c as for a solid
  made here). Project: XFSOLID + OH lines (cui_doc.c), replayed after the entities are read (sxf_regen_all).
- Refused with the reason (message "N solid(s) not transformed - ..."): non-uniform scale (5317 / 5318 + sld_make_brick_copy NOT PORTED); mirrored
  thin extrude / revolve (NOT DECODED flags); Boolean (tool copies), Sweep, Pattern, Loft (op not read here), Trim to surface / sheet, Draft / Trim
  associated to a plane; Move of a solid with toolpath ops; a rolled-back history; an imported solid not saved yet; a solid made in this session
  (**SXE-1**); McSldEntOp 0x48 / 0x60 records (never seen); and whatever the replay refuses (e.g. an op it does not replay, an arc the Transform cannot
  put in a system view).
- The extrude replay's loop nesting now works in the chain's plane (SLD_EXT_CHAIN_DATA normal / x axis; the Top plane gives the old x / y): a rotated
  copy's chains are not in XY.

## 4. Oracle
TOMBSTONE.mcam (eMastercam 2017 Horizontal Machining with Indexing tutorial) holds rotated copies ("Copy of top vice" x 4, "Copy of mid vice",
"Copy of bottom", "Copy of Solid for stock"): the copies' chain data are the originals' through the rotation (origin xform_pt, direction / normal /
x axis xform_vect) - section 2.1's Extrude row on Mastercam's own output.
Run (scratchpad scene sx_tomb): TOMBSTONE.mcam, "top vice" / "mid vice" / "bottom" (ids 26 / 27 / 28) selected, Rotate -90 deg Copy, exported:
all three replay with the stored names (strict) and are written. "top vice" copy vs Mastercam's "Copy of top vice" (id 57), sld_hist -v with ids /
eptrs masked: identical (P, vectors, chains, flags, records and their kinds, targets, op names) except
- the name ("Copy of top vice" vs "top vice") and the chain plane's normal / x axis (Mastercam: the Right view, ours: the rotated Front view) -
  user_decisions.md SXE-7;
- the op version: ours was the file's (0x1c); Mastercam keeps the original op's (14) - FIXED (mcam_saveops.c: a transformed copy keeps its ops' ver).
- the ops' expanded byte (+0xb, f11): "mid vice"'s ops have 1, all 8 Mastercam copies 0 - FIXED (the copy's ops get 0: FUN_180267be0 makes each op
  anew from the factory and copies the class part, FUN_180262b90).
"mid vice" / "bottom" vs ids 56 / 55: the same result (only the name and the chain plane differ).

## 5. Replays added (sld_names.cpp replay_more)
Primitive (ocs_prim_ax over SLD_PRIMITIVE_PARAMS, solid_primitive_save.md 1 / 2), Thicken (ocs_thicken, solid_thicken.md 2), Shell (ocs_shell, the open
faces by their records), Draft types 0 / 1 / 2 (ocs_draft2; type 0's reference face = the last of list A, cui_sldsave.c's order; +0x71 negates the direction
for types 0 / 1). Each is held to the stored names. Not replayed: Draft to Extrude, Trim (its kernel's names are NOT DECODED), Sweep, Loft, Pattern.

## 6. New Fillet / Chamfer on a part solid (cui_fillet.c fl_new_part, cui_pedit.c pe_new_blend / pe_append_op)
The user's open question (TODO.md "solids read from a part: port the replay first, or write the op with id-0 records") has no answer in
user_decisions.md; the 2026-12-03 request ("port the missing replays ... then let the Modify commands work on them") chooses the replay. A pick on a part
solid replays its history; the picks are made on the replayed body and named by its records (sld_names_id), the op is appended as sld_fillet's new-op
path makes it (formats/solid_fillet.md 6.2) and the solid is regenerated: the new op's records are the replay's own (sld_names_rewrite, **SXE-5**).
Constant Fillet and the Chamfers only (the other Modify commands keep their message).
