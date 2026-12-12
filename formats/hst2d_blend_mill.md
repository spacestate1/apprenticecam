# 2D High Speed "Blend Mill" (opcode 134 / 0x86, style 4) - decode (2026-12-09, branch hst-dialogs)

Status: **decoded from code end to end** (page, chains, engine, NCI writer); **no oracle** (no stored Blend Mill op in any corpus).
Ported 2026-12-09 on branch hst-blend (section 11): CAM_BLENDMILL, viewer/cam2d_blendmill.c; **Unverified** (no oracle).

Rules for this file: every statement cites decompiled code; **inference** = reasoning on top of the code, labelled; **NOT DECODED** =
not read. Citation keys: **l.N** = `decomp/mcmill_all.c` line N (mcmill.dll). Record = the .mcam op record = `cur_op_exref` + 0x68
(`cur_op + X` = record `X + 0x68`); on the dialog pages the op pointer `page+0x1560` (P) gives record = `P + X - 0x2088`
(formats/dynamic.md). Dumps made for this file (gitignored, `decomp/blendmill/`): `drvcrv_module.c` (l.29946-39435, the module),
`msgmap.txt` / `msgmap2.txt` (MemDump of the HSTBlendPage message map 0x180336160-0x180336440), `surfrows.asm` (DisasmAt
0x180034110-0x180034330 and 0x1801b57a0-0x1801b58f0).

Not to be confused with the classic **Surface Finish Blend** (op 109, mcmsurf, formats/blend.md). The two share one design (the
same "BlendMill.cpp" family: the same parameter block layout +0x10 / +0x20 / +0x3c / +0x40 / +0x44 / +0x48, break_chain_to_points,
make_loft_surf, the same Along pass-count rule, the same Spiral morph) - the mcmill copy is the 2D one: XY lengths only, no
projection, plus compensation, extensions, finish passes, depth cuts and its own NCI writer. Section 7 maps the functions.

## 1. Overview
Two open (or closed) chains, or a chain and a point, are each broken into the same number of equally spaced points; point j of
chain 1 joined to point j of chain 2 gives straight **rulings**. **Across**: the passes are the rulings. **Along**: the passes run
from chain 1 to chain 2 through the points at the same fraction of every ruling. The chains are first optionally extended (lines
along the end tangents) and offset (compensation direction Off / Left / Right / Inside / Outside, plus wall stock). Passes are
ordered by the cutting method (Zigzag, One way, Spiral, From center, To center), cut as straight G1 moves at each depth level,
linked by plunge / retract / clearance moves, and optionally followed by contour finish passes along the walls.

```
bnci_2d_hmm (l.303516)  style op+0x11c0 (record 0x1228) == 4 -> FUN_1801b57a0 (l.303655, l.303627-303628)
  FUN_1801b57a0: (GetProdEnableBits() & 6) == 0 required; op by id -> cur_op; DoDrvCrv(3); ok when it returns 0
  DoDrvCrv(3) (l.35111): A = new 0xa8 block FUN_1800305b0 (l.34594); B = new 0x28 pass set FUN_180030960 (l.34720)
     FUN_180035a10(A)  (l.38007)  record -> parameter blocks (section 3)
     A+0x50 = 1; FUN_180032020(A, &B) (l.35743)  chains -> rulings -> passes -> order (section 5)
        FUN_180032740 = "dcGetCrvs" (l.36071, BlendMill.cpp)  chains, extensions, compensation, finish walls, rulings (section 4)
        Across: FUN_180032590 (l.35984, returns 0: passes = rulings)  /  Along: FUN_180032280 (l.35851)
        ordering / reversal / Spiral FUN_18002fe10
     FUN_1800349c0(A, &B) (l.37384)  NCI writer: depths, links, feeds, finish passes (section 6)
     error -> DoDrvCrv returns 0x76 (FUN_180032020 != 0 -> 0x11, FUN_180035a10 != 0 -> 2)
```

## 2. Pages and fields

### 2.1 Page tree (style 4)
MakeSpecificPages HST2D FUN_18026eb40 (l.425764-425884): slots 1, 5, 6, 0xb, 0xc, 0xd, 0x23, 2, 3, 0xe-0x12, 0x15, 0x14, 0x22;
**no slot 4** (stock, styles 0 / 1 only, l.425815); styles 3 / 4 add **slots 7 and 10** (l.425845-425848); multihead 0x16 with
product bit 0x40. Factory FUN_18026e210 (l.425345): slot 5 for style 4 = `FUN_18014edb0` = **HSTBlendPage, mcmillres dialog 353
(0x161)**; slot 6 = HST2DDepthCutsPage 25602 (0x6402); slot 7 = HST2DPeelFinishPassesPage 2833 (0xb11, FUN_180148bb0); slot 10 =
HSTContourLeadIOPage 3013 (0xbc5, FUN_180158ef0, styles 1..4). So the tree is the Peel Mill tree (formats/opdlg_port_audit.md
section 1) with the Cut Parameters page 353 instead of 2784. Depth Cuts 25602 hides the taper controls 1381 / 1252 for style 4
(FUN_180147e30, formats/opdlg_fields.tsv row 285). The Toolpath Type page 2783 picture for style 4 is 0x157 (dynamic.md).

### 2.2 Cut Parameters - mcmillres 353, HSTBlendPage (ctor FUN_18014edb0 l.234320, base HST2DCutParametersPageBase(0x161))
Methods: DDX FUN_18014f0c0 (l.234413), InitPage FUN_18014f250 (l.234466), MapToDlg FUN_18014f600 (l.234569), MapToOp
FUN_180150630 (l.235258), UpdateLocalOp FUN_1801508f0 (l.235385, extensions then base UpdateLocalOp then MapToOp), OnSetActive
FUN_180150180 (l.235021), Enter key FUN_180150010 (l.234929, by focus id: 846 / 812 / 816 / 842 / 1290 / 3395 / 3418 handlers),
message map (msgmap2.txt, decoded table below). Defaults = the defaults library's style-4 op (Mill_MM op 61 / Mill_Inch op 63, read
with a scratch walker over `shared Mcam2017/mill/Ops/*.mcam-defaults`; which op init_operation(0x86, 4) copies is not re-verified
here - the app's cam_default_op_record convention).

| ctl | label (template) | kind | page member | record | type / values | MM / Inch default | source |
|---|---|---|---|---|---|---|---|
| 816 | Cutting method: | combo | +0x8e08 | **0x1560** | s16: 0 Zigzag (2676), 1 One way (2677), 2 Spiral (2678), 3 From center (2687), 4 To center (2700) | 0 / 0 | InitPage l.234511-234525; MapToDlg l.234589; MapToOp l.235267-235268 |
| 1290 | Comp direction | combo | +0xbe50 | **0x17a8** | s32: 0 Off (1259), 1 Left (1261), 2 Right (1263), 3 Inside (2688), 4 Outside (2689) | 0 / 0 | InitPage l.234533-234547; MapToDlg l.234590; MapToOp l.235272-235273 |
| 1357 | (picture) | bitmap | +0xbc00 | - | comp index 1..4 -> 0x792e..0x7931, else 0x792d | | FUN_180150820 l.235334 |
| 1310 / 1359 | Tip comp | combo / pic | base | 0x2f8 (base class, op_is_tip_comp) | 0 Center / 1 Tip | | base DDX; formats/opdlg_fields_notes.md item 2 |
| 3418 | First pass feed reduction | edit (%) | +0xfbc8 | **0x17b0** | f64 %, MCReal range 0 .. 99 | 0 / 0 | InitPage l.234552-234554; MapToDlg l.234630; MapToOp l.235274 |
| 3395 | Max. stepover (%) | edit | +0x7e50 (value +0x8a50) | **0x1580** | f64 % of tool diameter | 50 / 50 | MapToDlg l.234576; MapToOp l.235265 |
| 812 | Max. stepover (distance) | edit | +0x7058 (value +0x7c58) | **0x1610** | f64 = D x % / 100 (recomputed from 0x1580 on every MapToDlg; the stored value is overwritten) | 10 / 0.25 | MapToDlg l.234578-234588; MapToOp l.235266 |
| 818 / 819 | Across / Along | radio | +0x8ee0 (value +0x8fc0) | **0x1562** | u8: 0 Across, 1 Along | 0 / 0 | MapToDlg l.234591 (byte != 0); MapToOp l.235269 |
| - | (hidden) | - | - | **0x1563** | u8, written **1** by every MapToOp (engine "+0x44", section 3) | 1 / 1 | MapToOp l.235270 |
| 842 | Distance | edit | +0x9218 (value +0x9e18) | (not stored) | = stepover distance x (846) / 100 | | MapToDlg l.234601 |
| 846 | % of stepover | edit | +0xa010 (value +0xac10) | **0x1558** | f64 stored as a fraction (record x 100 shown); record 0 -> 1.0; shown <= 0 -> 100 | 1 / 1 | MapToDlg l.234594-234600; MapToOp l.235271 |
| 3393 | Extend Entry | check group | +0xdaf8 | **0x1240** | u8 | 0 / 0 | MapToDlg l.234615; UpdateLocalOp l.235393-235394 |
| 625 | Additional entry distance | edit | +0xdfd8 (value +0xebd8) | **0x1278** | f64 length | 0 / 0 | MapToDlg l.234617-234619; UpdateLocalOp l.235397 |
| 3394 | Extend Exit | check group | +0xdd68 | **0x1272** | u8 | 0 / 0 | MapToDlg l.234616; UpdateLocalOp l.235395-235396 |
| 623 | Additional exit distance | edit | +0xedd0 (value +0xf9d0) | **0x1280** | f64 length | 0 / 0 | MapToDlg l.234620-234621; UpdateLocalOp l.235398 |
| 750 | (picture) | bitmap | +0x8fc8 | - | Across 0xbab / Along 0xbac (FUN_180150780); focus hints: 812 / 3395 0xbad, 842 / 846 0x7933, 625 0x7936, 623 0x7935 | | l.235298; msgmap |
| 927 / 928 | Stock to leave on walls / floors | edit | base | 0x2e0 / 0x888 | f64 | 1 / 0.05 (both) | base DDX / UpdateLocalOp (l.230092-230093) |

Enables: Along (value 1) enables 842 / 846 / 841 / 844, Across disables them (MapToDlg l.234605-234614; radio handlers
FUN_18014f920 l.234635 / FUN_18014f9b0 l.234657). The extension edits are the check groups' buddies (UIGroupbox::SetBuddyCtl,
l.234622-234623). Japanese system language -> turningJapanese (l.234507).

Message map (msgmap2.txt, AFX entries 32 bytes; notification code / id / handler): 816 CBN_SELCHANGE FUN_18014fcf0 (dirty when the
combo differs from 0x1560); 818 / 819 BN_CLICKED FUN_18014f920 / FUN_18014f9b0; EN_KILLFOCUS: 812 FUN_18014fe70 (Distance 842 =
dist x %846 / 100, % 3395 = dist / D x 100, then MapToOp FUN_180150630 when it changed), 3395 FUN_18014ff80 (when modified: dist =
D x % / 100, 842 = dist x %846 / 100), 842 FUN_18014fbb0 (846 = 842 / dist x 100, dist floored at tol), 846 FUN_18014fc60 (842 = dist
x 846 / 100), 625 / 623 FUN_18014fdb0 / FUN_18014fe10 (dirty), 3418 FUN_18014ff30 (dirty when modified); 1290 CBN_SELCHANGE
FUN_18014fd50 (dirty + picture); EN_SETFOCUS: the picture hints; EN_UPDATE 812 / 842 / 846: FUN_180150620 / 600 / 610 (not in the
decompile, **NOT DECODED**, inference: dirty flags); ids 1447 / 1452 (BN_CLICKED, pictures 0x7936 / 0x7935) are not in template 353
(dead entries). "D" = page member +0x7040 (base class), OnSetActive l.235047-235049 uses record 0x350 (P+0x23d8) for it.
OnSetActive also writes P+0x14ec = 2 and P+0x19f0 = 0x161 (dialog header, below record 0).

### 2.3 Other pages read by the engine
- Finish Passes 2833 (formats/dynamic.md; viewer/core_ui/cui_opfields.inc l.453-468): 0x1241 Finish pass, 0x1780 Number of passes
  (s32), 0x1788 Spacing, 0x14c4 / 0x14b8 feed override, 0x14c5 / 0x14c0 spindle override, 0x1290 (label "Machine finish passes only
  at final depth"; the engine tests it as below), 0x126e finish cutting method 0 Climb / 1 Conventional, 0x8c8 Keep tool down, 0x5d0
  compensation type. MM defaults: 0x1241 0, n 1, spacing 10 (Inch 0.05), 0x1290 0 (Inch 1).
- Depth Cuts 25602: 0x868 on, 0x870 max rough step, 0x878 finish cuts, 0x880 finish step (cam2d.c hst_depths).
- Linking 2836: heights 0x170 / 0x178 / 0x179, 0x180 / 0x188 / 0x189, 0x190 / 0x198, 0x1a9 rapid retract, 0x319 (cam_fileop.c l.1133).
- Break Through 25599: 0x13d0 on / 0x13d8 amount for 2D HST (opdlg_fields.tsv row 47).
- Lead In/Out 3013: read only by the finish-pass writer FUN_180094540 (records 0x8f0 / 0x990, dynamic.md).
- 2D HST tolerance record 0x1288 (op+0x1220; MM 0.025 / Inch 0.001); HEM feed override block op+0x1698 (prm_hem).

## 3. Record -> parameter blocks (FUN_180035a10 l.38007-38160)
DoDrvCrv's block A (0xa8 bytes, ctor l.34594): A+0x90 "Blend" block (0x78), A+0x98 "tool" block (0x60), A+0xa0 "heights" block (0x58).

| block | record | meaning | line |
|---|---|---|---|
| Blend +0 | op id | | 38071 |
| Blend +0x3c | 0 | chain sync mode (-> g_chain_sync_mode in dcGetCrvs) | 38072 |
| Blend +0x40 | 0x1562 | 1 Along / 0 Across | 38073 |
| Blend +0x44 | 0x1563 | always 1 from the page (the "2D" flag of the 3D twin) | 38074 |
| Blend +0x48 | 0x1560 (s16) | cutting method 0..4 | 38075 |
| Blend +8 | 0x1288 | tolerance | 38076 |
| Blend +0x20 | 0x1558 | along fraction; <= tol_exref (strictly below, not equal) -> 1.0 | 38077-38081 |
| Blend +0x50 / +0x18 / +0x38 | 1 / 1.0 / 3 | constants | 38082-38084 |
| Blend +0x10 | 0x1610 | max stepover distance; < A+0x70 (0 at that time, the ctor's value; 1e-6 is set later) -> 0.05 | 38085-38089 |
| Blend +0x60..+0x70 | -1e38 | the start point slot (FUN_1800349c0) | 38091-38093 |
| Blend +0x54 / +0x58 / +0x28 / +0x30 | 0x12e8 / 0x12e9 / 0x12f8 / 0x12f0 | the 3D twin's short-gap fields; no reader in the 2D path (FUN_180032020 / FUN_1800349c0 read +0x10 / +0x20 / +0x40 / +0x44 / +0x48 / +0x50 / +0x60-0x70 / +8 / +0x18 only) | 38094-38097 |
| tool +0x48 / +0x50 | 0x350 / 0x358 | D / corner radius | 38067 / 38066 |
| tool +0x30 / +0x38 / +0x40 / +0x58 | 0x378 / 0x380 / 0x388 / 0x390 | feed / plunge / retract rate / spindle | 38058, 38060, 38061, 38065 |
| tool +0 / +8 / +0xc / +0x10 / +0x14 / +0x20 / +0x28 | 0x348 / 0x160 / 0x164 / 0x168 / 0x398 (s16) / 0x370 / 0x374 | not read in the 2D path | 38056-38070 |
| heights +0 / +8 / +0xc | 0x170 / 0x178 / 0x179 | clearance, inc, on | 38044, 38042, 38043 |
| heights +0x10 / +0x18 / +0x1c | 0x180 / 0x188 / 0x189 | retract, inc, on | 38054, 38052, 38053 |
| heights +0x20 / +0x28 / +0x30 | 0x190 / 0x198 / 0x1a9 | feed plane, inc, rapid retract | 38049, 38047, 38051 |
| heights +0x40 | 0x2e0 | wall stock | 38045 |
| heights +0x34 | **0x1239** | "comp to tip" (A+0x88 = corner radius when set) - **not** the page's Tip comp record 0x2f8; consumer of the global NOT DECODED | 38055, 38103-38105 |
| heights +0x50 | 0x1230 | no reader found in the 2D path | 38040 |
| A+0x70 / +0x80 / +0x60 / +0x68 | 1e-6 / 1 deg / cos 15 deg x2 | constants; A+0..+0x40 = a frame from the active view (not read in the 2D path) | 38098-38150 |

## 4. Chains, extensions, compensation: FUN_180032740 "dcGetCrvs" (l.36071-37043; asserts name "BlendMill.cpp" / "dcGetCrvs")

### 4.1 Chaining and roles
- New op (hmm_2d, dynamic.md): styles 3 / 4 chain at once with FUN_1801ba4c0 (l.306330): `chain_it_sync(blend_tp_title, ..)`,
  sld_chains_to_toolp_op, get_chain_depth (op+0x138 = depth unless op+0x140), get_chain_depth_op, check_chains_3d, **save_chain(..,
  role 0, ..)**. The chain dialog 25671 is not shown for style 4. Prompt blend_tp_title (l.303439-303513): "%s%s%s%d" = mcmillres
  **2631 "Blend: define "** (style 4; 2646 "Peel: define " for style 3; 2692 "2D HST: define " otherwise), chain_sync_msg's text,
  **2446 "chain "**, chain count + 1. Chain syncing (sync nodes, modes 0-6) is formats/chaining.md "Sync modes".
- Geometry edit from the op manager: chain_edit (the Chain Manager), COpMgrTree case 1 (dynamic.md).
- Engine: `chains_from_db(0, ..)` (role 0 only; l.36283), get_chain_depth -> DAT_1804a8258 (the depth used by set_depths, l.36285);
  **number_of_chains != 2 -> post_warning 0xa9a = 2714 "Finish/Blend needs exactly two chains"** (l.36286, l.37017-37022);
  **Blend +0x10 < tol_exref -> post_warning 0xb03 = 2819 "Blend max. stepover is set to zero"** (l.36288, l.37012-37016). Both
  views must resolve (find_view_m of the tool plane op+0x628 / 0x622 and cplane op+0x578 / 0x572, l.36277-36282), else error 0x11.
- No containment / avoidance / air / entry roles are read. A chain may be a **single point** (handled in 4.4 and by
  break_chain_to_points: n copies of the point, formats/blend.md 4.2).

### 4.2 Globals and step (l.36290-36315)
g_chain_sync_mode = 0; stock_to_leave = wall stock; cutter_radius = D / 2; cutter_corner_radius; cutter_orientation =
cc_computer_char(op+0x568); comp_to_tip = record 0x1239; init_depth = record 0x180; init_feedrate / plunge_rate. Their consumers in
this path are **NOT DECODED** (ccomp_pock receives its distance explicitly). **step** = Blend +0x10 (stepover); with Along and
(+0x44 = 0 and +0x4c = 0, or +0x44 = 1) and fraction > 1e-6: **step = stepover x fraction** (l.36307-36316). The same step goes to
break_chain_to_points and make_loft_surf. A temp file "boundary.dat" (GetTempDirectory) holds the chain points (l.36317-36331;
open failure -> 0xf).

### 4.3 Extensions (l.36334-36606)
e = record 0x1278 when 0x1240 is on, x = record 0x1280 when 0x1272 is on (l.36334-36342). When e > nc_tol or x > nc_tol: each
chain's CHAIN_ENT +0x10 is numbered (1, +1 after each type-2 sync node, l.36352-36360), chains_to_pock_bounds(.., tol = record
0x1288), and per bound a new bound of n + 2 slots (RecordBoundaries_Add_PockBnd l.36369):
- **entry**: first entity not 'P' and e > nc_tol: start point S (get_gt_endpoints), start tangent: line = p2 - p1; arc (centre
  +0x18 / +0x20, r +0x28, start angle +0x30, sweep +0x38) at angle a = start: (-r sin a, r cos a) |sweep| for sweep > 0, (r sin a,
  -r cos a) |sweep| for sweep < 0, 0 for sweep 0; normalised (FUN_180031530), negated; a line 'L' from S + e t' to S (t' the
  negated tangent), +0x78 = 0, +0x70 copied from the first entity (l.36377-36428);
- the entities copied;
- **exit**: last entity not 'P' and x > nc_tol: end point E, tangent at a = start + sweep (same formula, not negated); a line from E
  to E + x t, +0x70 from the last entity (l.36472-36540).
Then the two bounds are linked, pock_bounds_to_chains, and the source chains' type-2 sync nodes are re-inserted into the new chains
where the CHAIN_ENT +0x10 section number changes (insert_chain_ent loop l.36575-36600; **inference**: the numbering survives
chains_to_pock_bounds in the entities' +0x70). Without extensions: copy_chains (l.36608).

### 4.4 Side flag (l.36611-36697)
Number again, chains_to_pock_bounds -> two bounds B1, B2 (chain order). P = start point, T = start tangent (eval_gt_pt / eval_gt_tan
at 0). cross(u, v) = ux vy - uy vx.
- neither starts with a point: **flag = cross(T1, P2 - P1) >= 0 and cross(T2, P1 - P2) < 0** (l.36680-36694);
- B1 a point Q, B2 not: flag = !(cross(T2, Q - P2) > 0) (l.36621-36651);
- B1 not, B2 a point Q: flag = cross(T1, Q - P1) > 0 (l.36655-36668);
- both points: flag = 0.
(**inference**: flag = 1 when chain 2 lies on the left of chain 1.)

### 4.5 Compensation (l.36695-36771)
r0 = D / 2 when record 0x17a8 != 0, else 0; s = wall stock (0x2e0) + (0x1241 finish on ? n (0x1780) x spacing (0x1788) : 0);
**offset d = r0 - s for Outside (4), r0 + s otherwise** (l.36698-36712). Side per chain i (B1 first; l.36717-36752):

| 0x17a8 | chain 1 | chain 2 |
|---|---|---|
| 0 Off, 3 Inside | flag ? 'L' : 'R' | flag ? 'R' : 'L' |
| 1 Left | 'L' | 'L' |
| 2 Right | 'R' | 'R' |
| 4 Outside | flag ? 'R' : 'L' | flag ? 'L' : 'R' |

`ccomp_pock(B, &out, d, side, 0.785398, 1, 0, 0)` per chain, appended (l.36756-36757). For Off and Outside a second offset of
each chain (same side) is kept for the finish walls: d2 = D / 2 + d + s for Outside, -D / 2 for Off (l.36758-36767). Then
pock_bounds_to_chains, the sync nodes re-inserted again (l.36771-36796), and **break_chain_to_points(offset chains, 0, 1, 2, step,
"boundary.dat", &npts, ..)** (l.36801). (Record 0x17a8 >= 5: the uncompensated chains are broken directly, no finish walls, l.36975-36979.)

### 4.6 Finish walls (l.36802-36967; only when 0x1241 is on)
W = the second offsets (Off / Outside) or the uncompensated bounds (Left / Right / Inside) (l.36805-36808). If flag == record 0x126e
(finish Climb 0 / Conventional 1): G48 = copy of W's second bound, X = W's first; else G48 = copy of the first, X = the second
(l.36809-36830). G50 = X **reversed** (entities in reverse order; lines swap ends; arcs start += sweep, wrapped into (-2pi, 2pi),
sweep negated; l.36833-36935). The finish list DAT_1804a8240 (l.36940-36966):
- Left (1): 0x126e = 0 -> G48, else G50; Right (2): 0x126e != 0 -> G48, else G50 (one wall);
- Off / Inside / Outside: flag == 0x126e -> [G50, G48], else [G48, G50] (two walls).
The leftovers are freed; FUN_1801ade30 frees the offset chains (l.36973).

### 4.7 Rulings (l.36994-37005; FUN_180034110 l.37045)
`make_loft_surf(0, ent buffer, 2, npts, step, &nseg, 0, &ok)` (l.36994; formats/blend.md 4.3: one cubic span per column between the
two chains, written to "surf.tmp"); FUN_18002fa90 sizes the array; **FUN_180034110(nseg + 1, npts, npts, tool plane)** reads, for
every column j = 1..npts, **row 1 and row nseg + 1** (dcGetSurfPt indexing (row - 1) + (col - 1) x rows, l.37118; the row / point
arguments confirmed in surfrows.asm 0x18003426e-0x1800342b9: R9 = 1 with point slot 0, then R9 = rows with slot 1) into a 2-point
curve: **ruling j = the straight line chain1[j] -> chain2[j]** (as the 3D twin FUN_180031ed0). The interior rows are not used.
Count = npts; break_chain_to_points: n = (int)(1 / step x max section length + 2), 2..0x7fff, each chain at its own equal spacing
(formats/blend.md 4.2; type-2 sync nodes split the chains into sections, decomp/blend/loft_core.c FUN_1801ea9c0 l.623-760, whatever
g_chain_sync_mode is).

## 5. Passes and order: FUN_180032020 (l.35743-35848)
1. dcGetCrvs != 0 -> 0x11 (l.35763-35766).
2. **Across** (Blend +0x40 = 0): FUN_180032590 returns 0 - the passes are the rulings (l.35767-35768, l.35984).
   **Along** (+0x40 = 1 and +0x44 = 1): FUN_180032280 (l.35851-35981); (+0x40 = 1, +0x44 != 1: no pass building, unreachable from
   the page):
   - the rulings to the construction plane (FUN_1800361f0 -> FUN_1800300e0 world_to_view(cplane op+0x572), l.35890);
   - len_j = XY length of ruling j (FUN_18002d1c0 l.32248), max = the largest (rulings with < 2 points skipped);
   - **m = (int)(max / stepover), m >= 1; if max / m > max(1.05 stepover, 2 x tol (Blend +8)) then m += 1** (l.35906-35917);
   - m + 1 passes; **pass i point j = the point at XY length i x len_j / m along ruling j** (FUN_18002e1d0(1, ..) l.32935: linear
     interpolation, z too; beyond the end -> the last point) (l.35924-35960); back to world (view_to_world, l.35971); rulings freed.
   This is the 3D twin's "Along 2D" FUN_180030a90 (formats/blend.md 4.5).
3. **From center (3) / To center (4)**: the pass list permuted (FUN_180036170 swaps, l.35779-35801):
   `k = 0; for (u = n; u > 1; u--) { j = u / 2 + k; while (k < j) { swap(j, j - 1); j--; } k++; }` - e.g. n = 5 gives 2, 3, 1, 4, 0
   (centre first, alternating outwards); To center then reverses the list (0, 4, 1, 3, 2).
4. **Zigzag (0), From center, To center**: every odd-indexed pass (after the permutation) reversed (FUN_18002fb10 l.34126, l.35803-35818).
5. **Spiral (2) with Along**: for i = 0 .. n - 2: FUN_18002fe10(pass i, pass i + 1) (l.35820-35837): when the two have equal point
   counts and pass i's 3D length L >= tol: point k of pass i (k >= 1) becomes (1 - s/L) P[k] + (s/L) Q[k], s = pass i's original
   length to point k (l.34296-34395) - the 3D twin's FUN_1800c53a0 (viewer/cam3d_blend.c bl_spiral). FUN_1800325a0 (surface normals,
   l.35993) runs only with +0x44 = 0 and +0x50 = 0 (unreachable from the page; Blend +0x50 = 1). One way and Spiral-Across: unchanged.

## 6. NCI writer: FUN_1800349c0 (l.37384-37845)
- Feeds: HEM override (prm_hem::OverrideFeedsAndSpeeds(op+0x1698)): feed = op+0x16b8, spindle = round(op+0x16c0), restored at the
  end (l.37494-37506, l.37838-37843). **First pass feed reduction** (record 0x17b0 > tol): reduced feed f' = f - f x % / 100
  (l.37611-37616), used for pass index 0 and, with To center, pass index 1 (the two outer passes) (l.37653-37657, l.37690-37697).
- No passes -> error 0xb (l.37511). Depth (l.37514-37531): set_depths(op, chain depth DAT_1804a8258, &zf); with depth cuts (record
  0x868, op+0x800) calc_depth_cuts(op, zf, &total, &nrough, &rough) (cam2d.c hst_depths), nf = total - nrough. Level z (each level,
  l.37663-37677): nrough > 0 ? nrough-- : (nf > 0 ? nf-- : stop); **z = nf x fs (record 0x880) + zf + nrough x rough**, then **minus
  the break-through amount 0x13d8 when 0x13d0 is on - at every level** (l.37675-37677; as decompiled; not applied without depth
  cuts); top_of_stock = the previous level's z after the first (l.37669-37671); set_heights(z, top). Same levels as hst_depths.
- SetActivePlane(1, cplane op+0x570); a local copy of the op is the link-move operation (l.37532-37600).
- Start (l.37617-37648): markers -4, -6, set_heights, **wr_sof**; the first point of pass 0 to the active view; **plunge_move(op,
  (x, y), z, ..)** (the code adds record 0x180 to the point's z first, but plunge_move takes a p_2d); marker -7.
- Pass loop over levels x passes (l.37649-37800): marker -6; per point (world_to_2d of the active view): with retract on (record
  0x189) the first point of a pass while the tool is up -> **plunge_move** there (first-call flag local_536c); otherwise
  **gr_lin_mill(feed, z, flags)** - flags bit 0 = first move after a plunge, bit 1 = the last point of the pass for the retracting
  methods or the last pass of a level (l.37706-37750). After the pass: marker -7; **retract_move** for One way, From center, To center
  and Spiral-Across ((m - 1) & ~3) == 0 && m != 2, or m == 2 && Across) (l.37756-37762) - Zigzag and Spiral-Along feed straight from
  one pass end to the next start. With retract on, the retracting methods also clear the "tool down" state so the next pass plunges.
- End of a level (l.37766-37796): **finish passes** when 0x1241: spindle override (0x14c5 -> op+0x328 = 0x14c0) once; wr_sof when no
  depth cuts, or record 0x1290, or the last level; for each wall of DAT_1804a8240: retract_move to the last point, bnci_wr_ctour_marker
  (1, 1, 1, z, top, 0, 0, 1, n_actual_depth_cuts, 0), **FUN_180094f20 -> FUN_180094540** (the Dynamic Contour / Peel finish-pass
  writer; its arguments from the disassembly at 0x18003548d: last = the depth count, plunge_retract = 1 - formats/hst2d_finish_passes.md
  3), retract_move.
  Then, when passes remain: clear_move, or retract_move when clearance is on (0x179) and "only at start and end" (0x319) (l.37800-37808).
- End (l.37810-37830): marker -6, **clear_move**, markers -7, -5; DAT_1804a8240 freed. Errors 0x14 (write), 99 (null pass).
- All motion is straight G1 between pass points (no arcs) at the level's z; the passes' own z is dropped (world_to_2d).

## 7. Ported vs new
| piece | Mastercam | ours | size of new code (rough) |
|---|---|---|---|
| record fields, page 353 | section 2 / 3 | none (no 353 rows in cui_opfields.inc) | 30 field rows + ~60 lines enable / kill-focus math |
| chaining prompt / sync | FUN_1801ba4c0, blend_tp_title | chain_it_sync ported for G_SLOFT only (chaining.md); 3D Blend uses the prompt | ~40 lines |
| 2-chain check, messages 2714 / 2819 | l.36286 / l.37014 | cam2d.c gen_blend has 2714's text (mcmsurfres 369) | ~10 |
| extensions | l.36334-36606 | none | ~80 |
| side flag | l.36611-36697 | none | ~40 |
| ccomp_pock (open chain offset) | mccore | rm_ccomp_pock (cam2d_remach.c l.1833, MCCECalcContourOffset) | reuse |
| chains_to_pock_bounds | mccore | ported (cam2d.c etc.) | reuse; pock_bounds_to_chains NOT ported (inference: not needed if the bounds are sampled directly) |
| break_chain_to_points / rulings | core 1801ea480, l.37045 | cam3d_blend.c break_chains (polyline input) | ~30 (sample lines / arcs by creep length) |
| Along count / point-at-length / Spiral / Zigzag | l.35851, l.32935, l.34296, l.34126 | cam3d_blend.c (Along 2D, bl_spiral, reversal) | share ~120 |
| From / To center order | l.35779 | none | ~15 |
| NCI writer | l.37384 | plunge_move / retract_move / clear_move / gr_lin_mill / wr_sof / set_heights / hst_depths in cam2d*.c | ~200 |
| finish walls + FUN_180094540 | l.36802, mcmill_hst2d_dyn.c l.4515 | ported for all three styles (cam2d_blendmill.c fin_prm / fin_pass; formats/hst2d_finish_passes.md) | shared port, ~300 |

## 8. Oracle
None. Corpora: user parts (1381 parts, 41 2D HST ops: 37 Dynamic, 3 Area, 1 Core Roughing; formats/audit_2026-11-09_highspeed_2d.md
l.5) - no style 4. Internet corpus (`<mastercam-samples>/net`): TRIAGE_ops_detail.tsv lists 5 opcode-134 ops
(HS Dynamic.mcam x4, Propeller.mcam; its "style" column is not record 0x1228); their records are not 0x2938-byte 2017 op records
(a scratch scan of both files found none), so no style can be read. The defaults libraries hold a style-4 op (Mill_MM op 61, Mill_Inch
op 63) with parameters and no toolpath. Possible unit route (inference): tools/peloader on mcmill.dll for FUN_180032280 /
FUN_180032020 (pure pass arithmetic on point arrays), as TODO.md l.256 proposes for the region builders.

## 9. NOT DECODED
- (decoded 2026-12-09, formats/hst2d_finish_passes.md: FUN_180094f20's arguments, FUN_180095000, FUN_180094fb0.) Still open there: the
  finish passes' leads (FUN_180051990 with Lead In/Out), Control / Wear comp codes, FUN_180053e70 for Keep tool down.
- The consumers of the globals set at l.36290-36305 (stock_to_leave, cutter_radius, comp_to_tip from record 0x1239 vs the page's
  0x2f8, init_depth, cutter_orientation).
- EN_UPDATE handlers FUN_180150600 / 610 / 620 (not decompiled); message-map ids 1447 / 1452 (no control in 353).
- GetProdEnableBits bits 2 / 4 (FUN_1801b57a0 runs only when both are clear).
- Blend +0x4c (never written by FUN_180035a10 or the ctor) - irrelevant while +0x44 = 1.
- Which defaults-library op init_operation(0x86, 4) copies (style-matched op assumed, as the app's cam_default_op_record).
- (decoded) Record 0x1290: the page stores it inverted (opdlg_fields.tsv: 0x1290 = !checked), so "only at final depth" checked = 0 =
  FUN_180094540 runs at the last level only; wr_sof at every level when 0 is not checked.
- Mastercam's behaviour is unverified on output (no oracle).

## 10. Port plan
1. **Record + page**: BlendMillParams from section 3; template 353 rows in cui_opfields.inc (records, combos 2676-2700 / 1259-2689,
   enables, the % / distance kill-focus arithmetic of 2.2, 3418 range 0..99, 0x1563 = 1 on OK); un-refuse style 4 in the gallery
   (cui_opdlg.c l.651 / l.2955); page tree = Peel's with 353. Qt follows the shared model.
2. **Chaining**: style 4 chains at once with the "Blend: define chain N" prompt (role 0); engine errors 2714 / 2819 (mcmillres text).
3. **Geometry**: extensions (4.3), side flag (4.4), compensation through rm_ccomp_pock (4.5); refuse sync nodes until chaining
   supports them for this op.
4. **Rulings and passes**: sample both (offset) chains as break_chain_to_points (factor 1, sections = 1), rulings, Across / Along,
   order (section 5) - factor the shared helpers out of cam3d_blend.c (XY-length variant) rather than copying them.
5. **Writer**: FUN_1800349c0 over the existing link moves (cam2d.c), hst_depths levels with the break-through quirk, first-pass feed
   reduction, HEM override; refuse finish passes (0x1241) until FUN_180094540 is ported (shared with Dynamic Contour / Peel).
6. **Tests**: scenes for each method x Across / Along x comp direction x extensions (golden, unverified against Mastercam - say so);
   a unit check of the pass arithmetic if the peloader route works.

## 11. Port status (2026-12-09, branch hst-blend)
- Engine: viewer/cam2d_blendmill.c (`gen_blendmill`, #included by cam2d.c after cam2d_dyn.c / cam3d_blend.c, whose statics it uses:
  hst_record, hst_set_heights, hst_ht_byte, hst_depths, the rm_* pock_bound port, pat, bl_spiral). Type CAM_BLENDMILL (cam2d.h),
  opcode 134 style 4 both ways (cam_fileop.c, mcam_saveops.c), cam_cli `operation blendmill`. Marked Unverified (hst_unverified, and a
  "Unverified (ours)" static on page 353).
- Ported: two role-0 chains of lines / XY arcs (errors 2714 / 2819 with Mastercam's text), Extend Entry / Exit (4.3), the side flag
  (4.4), compensation Off / Left / Right / Inside / Outside through rm_ccomp_pock (4.5) with the wall stock, comp >= 5 (chains as they
  are), the sampling, Across / Along passes, the five cutting methods' order (5.3-5.5), the writer FUN_1800349c0 with plunge / retract /
  clear moves, first pass feed reduction, depth cuts (hst_depths) with the break-through at every level.
- Finish passes 0x1241 (2026-12-09, branch hst-finish): ported for leads off, comp type Computer / Off, Keep tool down off
  (bm_finish; formats/hst2d_finish_passes.md 3); page 2833 live for Blend Mill; scenes rt_blendmill_finish*. The other cases refuse.
- Solid chains: Solids-mode chaining allowed (FUN_1801ba4c0 l.306338 sld_init_solid_chains_selection; chain_it_sync -> run_chain_dlg
  param_6 = 0, decomp/chain_dyn/sync_range.c l.158): edge curves from cui_sldchain.c. Refused: file-loaded "Solid Chain" records (solid_idn > 0:
  the stored SldToolPOp edge ids are not resolved; the top-loop correlation is not used for Blend); HEM feed / speed override ("NOT PORTED"); record
  0x1239 set ("NOT DECODED": the comp_to_tip global's consumer); planes other than Top; point chains; chain sync sections; partial
  first / last entities; offsets in several pieces; Along with 0x1563 != 1; splines / 3D arcs in the chains.
- UI: the style list item 4 and the gallery / menu item start the op; chaining prompt "Blend: define chain N" (no Chain Options
  dialog); page tree = Peel's with 353 in the Cut Parameters slot; Depth Cuts 25602 hides 1381 / 1252 for style 4; 3013 hides 25324.
  Page 353: rows in formats/opdlg_fields.tsv / cui_opfields.inc, enables 842 / 846 by Along, the % / distance arithmetic of 2.2
  (cui_opdlg.c pf_custom / pf_custom_set, PAIR 3395 -> 0x1610), MapToOp at OK when the page was shown (0x1610 = D x 0x1580 / 100,
  0x1563 = 1, 0x1558 0 -> 1.0), pictures 1357 / 750 / 1359. Not ported: the 3418 range check 0..99 (MCReal DDV), the focus-hint pictures.
- Mastercam quirks copied: the break-through subtracted again at every depth-cut level; the engine reads tip comp from 0x1239 while the
  page writes 0x2f8; with retract off a pass after a retract feeds diagonally from the raised height; Zigzag / Spiral-Along feed straight
  between passes; a negative stepover becomes 0.05; Comp Off still offsets by the wall stock.
- Tests: op scenes rt_blendmill_* (tools/tests/op_scenes.txt), blessed as our output (no Mastercam reference).
