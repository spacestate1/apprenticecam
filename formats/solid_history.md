# Mastercam solids in a part file: solid entity, XT, history (ops) records (decoded 2026-10-23)

Scope: how a .mcx-9 / .mcam stores a solid and its feature history, how Mastercam regenerates it, and what a writer
must emit. Rule 1 applies: every fact cites its source; **NOT DECODED** = unknown, **[inferred]** = a reading of code /
data that is not proven. Companion docs: formats/mcam.md (file framing), formats/extrude.md (Extrude panel / P block),
formats/xt.md + formats/occt_accuracy.md (the XT itself).

Sources (mcgeomsld.dll, Ghidra `~/mastercam-re/ghidra_sld`, headless `-readOnly`; dumps in `decomp/solid_history/`):

| file | functions |
|---|---|
| `h1_read_save_regen.c` | `sld_save_solids` 0x1800c6b50 -> `FUN_1800c6d20` (writer), `mc_save_opsfile`, `FUN_18026b3c0` (McOpsFile read), `FUN_18026dc50` (McOpsFile write), `FUN_180266d90` (McOpsFile ctor), op factory `FUN_180267440`, `FUN_180267170` (add op), `sld_regen_solid`, `FUN_1802677f0` (regen-if-dirty), `FUN_18026c170` (rollback), `FUN_18026c590`, `mc_is_entity_a_brick`, `sld_remove_history_task`, `FUN_1800fa860` (remove history), `sld_make_brick_copy` |
| `decomp/mcgeomsld_read.c` (older dump) | `sld_read_solids` 0x1800c40a0, `mc_read_opsfile`, `mc_bypass_opsfile_read`, `sld_regen_solids`, `FUN_1800ce6e0` (PK_PART_receive / transmit) |
| `h2_op_base_extrude_toolp.c` | McOperation read `FUN_1802649f0` / write `FUN_180266560` / size `FUN_180263a70`; SldExtrudeOp ctor `FUN_18027abc0`, read `FUN_18027bbe0`; SldToolPOp read `FUN_18028e9d0` |
| `h3_chainop.c` | McChainOp ctor `FUN_180270230`, read `FUN_180271cc0` |
| `h6_op_readers.c` | McSldEntOp read `FUN_180274c80`, SldBodyOp read `FUN_18026f4f0`, SldExtrudeOp write `FUN_18027cb40`, Boolean / Chamfer / Fillet / Primitive / Revolve / Shell readers (not decoded further) |
| `h5_postload_replay.c` | `FUN_18026b6b0` (history replay), `FUN_180266b20`, `FUN_180271370`, `mc_op_updateToolEntPtrs` |
| `h7_brick_bodyop.c` | `sld_convert_CArray_tags_to_mc_ents`, `mc_create_body_op` |
| `h8_mceptr_entries.c`, `h11_entinfo.c`, `h10_sweep_naming.c` | `FUN_1802656b0` (op entity records from body tags), `FUN_180049510` / `FUN_180050bd0` (mcEntinfoPtr get / set), `FUN_180049740` / `FUN_180050e00` (mcEptrPtr get / set), `ps_sweep_sheet` (extrude naming) |
| `h4_attdefs.c` | `ps_open_parasolids` (the CNC/* attribute definitions) |
| `sld_op_vtables.txt` | VtableDump of every `Sld*Op` / McOperation / McOpsFile vftable (slot 19 = size, 20 = read, 21 = write) |

Parser: `tools/sld_hist.py PART [-v]` (new) dumps every solid, ops header and op; on all 17 user parts
(`<user-parts>/*.mcx-9`) **303 of 303 ops parse to their exact byte size** (108 solids). No other parts with
solids were available (Mastercam's templates contain none; <mastercam-samples>/net does not exist yet).

## 1. The two records of a solid

A solid is two DB entities plus a trailer:

### 1.1 SOLID_ID (class 0x10000) - the solid as a DB entity
Written with the other geometry by mccore (formats/mcam_write.md section 12); file record length 0x100. The body at
+0x68 is `mc_solid_ent` (`sld_init_solid_ent` 0x1800bd5c0, `sld_compute_bbox` 0x1800b0120, `sld_read_solids`):

| ent off | type | meaning | source / evidence |
|---|---|---|---|
| +0x00 | u32 | 0x10000 | |
| +0x06 / +0x08 / +0x20 / +0x30 / +0x34 | | colour / level / eptr / created time / ent_idn, as every entity (formats/mcam.md) | cube: eptr 0x0f884ea0, idn 267 |
| +0x48.. | 6 bytes | per-entity version stamp `12 41 00 01 05 01` in every user SOLID_ID | data (meaning per formats/mcam.md +0x48) |
| +0x68 | i32 | Parasolid body tag (runtime; stale value in the file, replaced by PK_PART_receive) | `FUN_1800ce6e0` writes `*param_2 = *parts` |
| +0x6c | i32 | 0 | `sld_init_solid_ent` |
| +0x70 | u16 | flags: init 1; **bit 2 (4) = solid rolled back / no current body**: set by `FUN_18026c170` (rollback), tested by `FUN_18026a920`; when set at save the XT is not written (xt_size 0) | `FUN_1800c6d20`, `sld_regen_solid` |
| +0x78 | 3 double | bounding box min, part units | `sld_compute_bbox` (ps_get_body_bbox); cube (-5,-5,-6) |
| +0x90 | 3 double | bounding box max | cube (5,5,0) |
| +0xa8 | u32 | **solid id N** (the `sld_N` of the XT key; next id = global DAT_1803e80cc, incremented by sld_init_solid_ent) | `sld_read_solids` matches SOLID_ID+0xa8 == the u32 after the XT |
| +0xb0 | ptr | McOpsFile* (runtime; garbage in the file, set by `mc_read_opsfile`) | |
| +0xb8.. | char[0x100] | solid name (runtime copy; the file record ends at +0x100, the stored name is the SOLIDXMT trailer) | `sld_read_solids` copies the trailer name to +0xb8 |

The bytes +0xb9..+0xff in the file are stale heap data (pointers) in every user part: [inferred] they are never read.

### 1.2 SOLIDXMT (class 0x20000) + XT + trailer + ops (section 13 of the file, `sld_save_solids`)
`sld_save_solids` picks by the target file version (MCFile+0x2c) `(major byte, solid ver, PK transmit version)`:
7 -> (7, 2, 100) ... 0x11 -> (0x11, 0x16, 0x104), **0x12 (X9, .mcx-9) -> (0x12, 0x1a, 0x10e = Parasolid 27.0)**,
default (2017 .mcam) -> (current_version_exref[2], **0x1c**, 0x118). Solids that `sld_can_save_as_v*` rejects are
skipped for old versions. Then per solid (`FUN_1800c6d20`), in reverse DB order (DAT_1803e8130 list, `lVar2--`):

```
u32 0x16c                                  (file versions 0 or > 9; else write_ent_to_disk)
SOLIDXMT ent, 0x16c bytes, all zero except:
  +0x00 u32 0x20000
  +0x48 u8  major byte (0x12 in the user's X9 parts)
  +0x49 u8  solid ver (0x1a in the user's parts; 0x1c = current)
  +0x68 char[0x100] XT key  "sld_N"  (sld_get_xmt_name)
  +0x168 u32 xt_size (0 when SOLID_ID flag 4 is set: no XT follows)
xt_size bytes: PK_PART_transmit output (".x_b" binary if ver >= 0xf, else ".x_t"), copied from a temp file
u32 solid id N                               (SOLID_ID +0xa8)
char name[ver > 0x1b ? 0x100 : 0x40]         (SOLID_ID +0xb8; '' in 92 of 108 user solids, user names otherwise)
ops block (section 2)
```
Verified on the user parts: the only non-zero SOLIDXMT bytes are +0x00..+0x03 (class), +0x48 = 0x12, +0x49 = 0x1a,
the name and +0x168.

Reader checks (`sld_read_solids`): a solid with major < 7, major > current, ... and ver != 0x1c gets: ver < 2 ->
sld 676 "Attempting to bypass solids created by an earlier (pre-release) version.", ver 2..0x1c accepted, ver > 0x1c
-> sld 678 "... more recent version." (bypassed via `mc_bypass_opsfile_read`). Env var `SLD_NOLOAD` bypasses all
solids. The XT is written to `<temp>/sld_N.x_b` and later received with `PK_PART_receive` (`FUN_1800ce6e0`, retried
with other option tokens on errors 0x3a9 / 0x22b). The SOLID_ID with +0xa8 == N is found among the already-read DB
solids; if none exists one is created (`FUN_18009be90` -> `dbput_solid`).

## 2. The ops (history) block = McOpsFile

### 2.1 Header (`FUN_18026b3c0` read, `FUN_18026dc50` write; McOpsFile ctor `FUN_180266d90`, 0xb8 bytes)
| bytes | McOpsFile field | meaning | values in user parts |
|---|---|---|---|
| u8 | +0x0c | **"needs regen" flag**: `FUN_1802677f0` replays the history only when it is != 0; cleared after a good replay; set to 1 when an op's re-check (vfunc 200) fails (`FUN_180267170`) or by `FUN_18026c590(ops,1)` | 0 in all 108 |
| u8 | +0x0e | NOT DECODED | 0 (18 solids) / 1 (90) |
| u32 | +0x10 | solid id N (ctor param) | = N |
| u32 | +0x14 | number of active ops = history position (rollback marker: `FUN_18026c170` uses +0x14-1 as the last active op); the reader restores it after adding the ops | = count in all 108 |
| u64 (u32 if file version < 0x11) | +0x20 | eptr of the SOLID_ID entity (save-time DB pointer) | = SOLID_ID +0x20 |
| u32 | +0x38 | op count | 1..9 |

Then per op: `u32 op type`, `u32 size` (vfunc slot 19 = 0x98), `size` bytes (slot 21 = 0xa8 write / slot 20 = 0xa0
read). The reader creates the op from the type with the factory `FUN_180267440`, appends it (`FUN_180267170`, which
also adds it to the Solids manager: `HistDlg_addOp`) and calls its Read; each Read re-computes its own size and
reports sld 259 / 225 on a mismatch. McOpsFile+0x08 = ops version: 0x1c, or the SOLIDXMT ver when that is not 0x1c
(`mc_read_opsfile`); all version gates below use it (user parts: 0x1a). File version < 0xb or `param_3`: toolpath op
types (`mc_opType_is_toolpath`) are not written (`FUN_18026a110`).

### 2.2 Op types (factory `FUN_180267440`; names = opmanres 27601 + type, mastercam.dll HistDlg; classes = vftables)
| type | name | class (ctor, object size) | in user parts |
|---|---|---|---|
| 0 / 1 / 2 | Extrude Cut / Extrude Boss / Extrude | SldExtrudeOp (FUN_18027abc0, 0x1b0) | 187 / 0 / 108 |
| 3 / 4 / 5 | Revolve Cut / Boss / Revolve | SldRevolveOp (FUN_1802881d0, 0x130) | 0 |
| 6 / 7 / 8 | Sweep Cut / Boss / Sweep | FUN_18028a430 (0xf8) - class name NOT DECODED | 0 |
| 9 | Fillet | SldFilletOp (FUN_1802805d0) | 0 |
| 0xa | Chamfer | SldChamferOp (FUN_180277a60) | 0 |
| 0xb / 0xc / 0xd | Boolean Remove / Common / Add | SldBooleanOp (FUN_180276ac0, 0xa0) | 0 |
| 0xe | Body (a "brick", imported / history removed) | SldBodyOp (FUN_18026e130, 0x198) | 0 |
| 0xf..0x13 | Block / Cone / Cylinder / Sphere / Torus | SldPrimitiveOp (FUN_180285cd0; formats/solid_primitive_save.md) | 0 |
| 0x14 | Shell | SldShellOp (FUN_180289bc0) | 0 |
| 0x15..0x17 | Loft Cut / Boss / Loft | SldLoftOp (FUN_180282db0) | 0 |
| 0x18 | Toolpath (solid chain of a toolpath) | SldToolPOp (FUN_18028c700, 0x170) | 8 (BRACKET4 x2 copies, buckle-*) |
| 0x19 | Draft Face | SldDraftFaceOp (FUN_180279b00; decoded 2026-11-28, formats/solid_draft.md) | 0 |
| 0x1a | Trim to surface/sheet | SldTrimOp (FUN_180290ba0; decoded 2026-11-28, formats/solid_trim_plane.md) | 0 |
| 0x1b | FBM Drill | SldFeatureDrillOp (FUN_18027d320) | 0 |
| 0x1c | Lathe Toolpath | SldFeatureLatheOp (FUN_18027ec90) | 0 |
| 0x1d | Thicken | SldThickenOp (FUN_18028c0b0; formats/solid_thicken.md) | 0 |
| 0x1e / 0x1f | (no opmanres name) | SldFXFOp (FUN_1802822b0 writes type 0x1e; read / write formats/solid_fillet.md 13.2) / [inferred from vtable address order] SldPatternOp (FUN_180283970) | 0 |
Other types: sld 278 "Unknown operation." Class hierarchy: McOperation <- McChainOp (Extrude, [inferred] Revolve /
Sweep / Loft) and McSldEntOp (ToolP, [inferred] Fillet / Chamfer / Boolean ...), SldBodyOp directly on McOperation.

**User parts: only Extrude (type 2), Extrude Cut (type 0) and Toolpath (0x18) occur** - 108 Extrude, 187 Extrude Cut,
8 Toolpath ops; no Boolean, Fillet, Boss, Body or primitive. Per part: every solid starts with one Extrude; cuts follow
(e.g. BRACKET4 sld_46: Extrude + 6 Extrude Cut + 1 Toolpath; test-cube-10mm sld_378: Extrude + 1 Extrude Cut;
tramming-rod sld_50: one Extrude).

### 2.3 McOperation base (read `FUN_1802649f0`, write `FUN_180266560`, size `FUN_180263a70`)
Sizes for ops version >= 0x19 and a 64-bit file (MCFile+0x31 == 0):
```
i32 n1;  n1 x McEptr record            (op+0x44 / op+0x48: the faces and edges this op created, see 3.2)
i32 n2;  n2 x McEptr record            (op+0x60 / op+0x68: see 3.2)
i32 n3;  n3 x u64                      (op+0x80 / op+0x88: NOT DECODED; non-zero only in cut ops, 3..28 values)
u16 len; char name[len]                (op+0x20, len = strlen + 1; e.g. "Extrude", "Extrude Cut")
u8 op+9, u8 op+0xa, u8 op+0xb, u8 op+0xc
u32 op+0x10                            (if 0 the reader clears op+0xc)
u64 op+0x18  = SOLID_ID eptr           (u32 if ops version < 0x19)
u32 op+0x34  = op id (0, 1, 2 ... in history order)
u32 op+0x30  = op type (repeats the type before the size)
u32 op+0x3c  = op version (ver > 8; 26 = 0x1a in all user ops; drives the version-dependent PK tokens, occt_3d_plan Q4)
u8 op+0x40, u8 op+0x41                 (ver > 0xf; 0 / 12 in all 303 user ops: NOT DECODED)
```
McEptr record, serialized 38 bytes (in memory 0x30; ver >= 0x18 has 64-bit refs, ver > 0xf has the two bytes):
`u64 id (mem +0x20), u32 kind (+0), u32 op id (+4), u64 ref1 (+8), u64 ref2 (+0x10), u32 (+0x28), u8 (+0x2c), u8 (+0x2d)`.
mem +0x18 = the Parasolid tag (runtime, not saved). The **id** is the record's own memory address at save time
(`FUN_18026c690` sets +0x20 = this); after load it is zeroed (`FUN_180266b20`), so it only has to be unique and
consistent with the refs that point at it. User data: x28 / b2c / b2d are 0 in all 10387 records, op id == the
owning op's id in all.

Op flag bytes: op+9 is set to 1 for every op after a load (`FUN_180268520` from `sld_read_solids`) and makes
`FUN_1800c1630` mark stock models / dependent toolpaths dirty; op+0xa = "failed" (set by SldBodyOp when the body
cannot be read; `FUN_1802677f0` reports the last failed op). op+0xb / +0xc / +0x10: NOT DECODED (all 0).

### 2.4 McChainOp part (read `FUN_180271cc0`), after the base
```
u8  op+0x90                         (0 in all user ops)
i32 nchains (op+0x94)
i32 count[nchains]                  (entities per chain, op+0x98)
i32 xa0[nchains]                    (op+0xa0: = the chain's first entity's reversed flag in 2,894 / 2,894 corpus chains (2026-11-18); its setter NOT DECODED)
per chain: count x u64              (op+0xb0: save-time eptrs of the chained wireframe entities, in chain order)
u8 xc0[nchains]                     (ver > 5; 0 in all)
u8 xa8[nchains]                     (ver >= 0x14; 0 in all)
per chain: count x u8               (op+0xb8: 1 = the entity is traversed end -> start)
```
Chain entities are referenced by their DB eptr (+0x20 of the line / arc record in the same file); the reader maps old
to new eptrs through mccore's old->new table (formats/mcam_write.md section 3). Verified on test-cube-10mm: the four
eptrs are the four lines (idn 259..262) of the 10 x 10 square at z 0; with the flags [0,1,1,0] the chain runs
(-5,-5) -> (5,-5) -> (5,5) -> (-5,5) -> back, continuous only with flag 1 = reversed.

### 2.5 SldExtrudeOp part (read `FUN_18027bbe0`, write `FUN_18027cb40`), after McChainOp
```
0x70 bytes  SLD_EXTRUDE_PARAMS, raw (op+0xd8; formats/extrude.md section 0 "P+x"; 0x54 / 0x68 packed for old files)
i32 ntrim   (op+0x148) ; ntrim x u64 (op+0x150) ; ntrim x 0x18 bytes (op+0x158)   trim-to faces: NOT DECODED (0 in all)
nchains x 0x60 bytes   per-chain data SLD_EXT_CHAIN_DATA (op+0x1a8): 3 double direction, then 9 doubles [inferred
                       PLANE_sf: origin, normal, x axis]; user data: (0,0,-1 | 0,0,0 | 0,0,1 | 1,0,0) 306x,
                       (0,0,1 | 0,0,0 | 0,0,1 | 1,0,0) 5x
```
P values seen (all 295 extrude ops): type 0 Create / 1 Cut; Create ops keep a stale P+0x08 target eptr in 49 of 108
(ignored for Create [inferred]); Cut target = the solid's own SOLID_ID eptr in all 187; distance method 0 / 1 (Through
all); distance; vector (0,0,-1) mostly; all bools 0; draft angle 0.0872664626 rad (5 deg default); thin 1.0 / 1.0.
Example test-cube-10mm: op 0 Extrude, distance 6.0, vector -Z (bbox z -6..0 matches); op 1 Extrude Cut, Through all,
chain = one arc r 1.5 at the origin (idn 263).

### 2.6 Other classes (only what the user parts need)
- **SldToolPOp (0x18)**: McSldEntOp part (`FUN_180274c80`: u8, i32 n + n u64 + n x 0x18, i32 n2 + n2 u64 + n2 x 0x18,
  u8 flag (+ n2 bytes), i32 n3 + n3 x 0x48, i32 n4 + n4 x 0x60 pick records), then `FUN_18028e9d0`: u64, i32 + bytes,
  i32 + bytes, i32 + n shorts + n strings, i32 + n ints + n strings, u16, i32 + shorts, i32 + n sub-records (each u32
  flag, flag != 0 -> object `FUN_180278610` NOT DECODED; all 0 in the user parts). BRACKET4's op 7: one 0x60 pick
  record (eptr + point (7, 7.5, -8) ...). The chain itself is rebuilt by rolling the solid back (formats/mcam.md
  "Solid chains"). The field meanings, the face-id -> McEptr record resolution after load (FUN_18026a240) and the writer chain:
  formats/surface_selection.md 7 (stage S3, viewer/sldtoolp.c).
- **SldBodyOp (0xe)**: base, then `u32 size + size bytes of XT` (its own transmit "sld_N_bo"), read back with
  `ps_read_body` - a brick stores its body twice (SOLIDXMT XT + this op).  **Decoded 2026-11-19: formats/solid_import_save.md** (records, name "", the op XT's CNC/mcEntinfoPtr attributes; 424 / 424 corpus
  body ops regenerated byte for byte; written for imported STEP solids).
- Boolean / Fillet / Chamfer / Revolve / Primitive / Shell readers are dumped (`h6_op_readers.c`) but not decoded:
  no user data to verify them against. **NOT DECODED.** (2026-11-18: **SldFilletOp decoded** in formats/solid_fillet.md 6,
  proven on 858 sample-part ops; it also decodes the base's u64 list op+0x80 for fillet ops = the ids of earlier records
  the op consumed (`FUN_18004a4b0`), and the record kinds 0x2e / 0x17 / 0x2d / 0x33.)

## 3. Face / edge identity

### 3.1 Parasolid attributes (`ps_open_parasolids` 0x18004d370)
Mastercam defines seven attribute definitions (PK_ATTDEF_create, class token 0x16ae):

| name | owner class tokens | fields (tokens) |
|---|---|---|
| CNC/mcEptr | 0x138c, 0x138a, 0x7d3, 0x7d2 | 1 x 0x170d |
| CNC/mcEntinfo | same 4 | 4 x 0x170d |
| CNC/mcEntSel | 0x138c, 0x138a, 0x1389 | 1 x 0x170d |
| CNC/mcColor | 0x138c, 0x138a | 1 x 0x170d |
| **CNC/mcEptrPtr** | 0x138c, 0x138a, 0x7d3, 0x7d2 | 1 x 0x1715 |
| CNC/mcEntinfoPtr | same 4 | 0x170d, 0x170d, 0x1715, 0x1715 |
| CNC/mcEntSelPtr | 0x138c, 0x138a, 0x1389 | 1 x 0x1715 |

(Token names NOT DECODED - no Parasolid headers; by the XT data 0x170d is an int field and 0x1715 a pointer field.)

**In the XT of every user solid (108/108) there is exactly one ATTRIB_DEF, "CNC/mcEptrPtr"** (XT: type_id 9000,
actions [0,0,0,0,3,6,0,0], legal_owners [0,0,0,0,1,0,1,0,0,1,1,0,0,0], fields [9]), and **one ATTRIBUTE per FACE and
per EDGE** (e.g. cube 7 + 14, BRACKET4 34 + 74), each with its field pointer = null (1): pointer fields are not
transmitted. mcEntinfoPtr (set during feature creation, `FUN_180050bd0`) is deleted before save
(`FUN_180041d20`); no mcColor attributes in the user parts (no face colours). A writer must reproduce this (task A):
the ATTRIB_DEF + ATT_DEF_ID "CNC/mcEptrPtr" + one empty ATTRIBUTE per face and edge.

### 3.2 McEptr records = Mastercam's topological names
`FUN_1802656b0` (op, n, tags): for each face / edge tag of the op's result, the record is filled from the tag's
mcEntinfoPtr attribute (`FUN_180049510`: kind, op id, ref1, ref2), or kind 0x34 (face) / 0 (edge) when it has none
(message sld 677), and the tag gets an mcEptrPtr attribute pointing at the record (`FUN_180050e00`). So
**mcEptrPtr(face or edge) -> McEptr record**, and the records are the persistent names that later ops and toolpaths
use (refs between records, `HistDlg`, SldToolPOp).

Kinds (`ps_sweep_sheet` 0x1800530c0 sets them for Extrude). **Corrected 2026-11-18** (decomp/solid_history/h10_sweep_naming.c,
`FUN_18004a8f0`; the earlier table had 4 and 31 swapped): in the swept-entity loop the entity checked with `PK_FACE_ask_body` (a face) gets
0x1f and the swept copy of the entity that carried kind 1 gets 4; `FUN_18004a8f0` returns a body's edges, then its faces, and the op-0
records follow that order (cube: [19 x 4, 4 x 4, 1 x 4 | 31 x 4, 56 x 2]; a circle [4, 1 | 31, 56, 56]). Geometric check: test-cube's Cut
keeps the tool's kind-1 edge at z 0 (the chain plane) and makes the z -6 edge new (kind 24) - kind 1 is the edge in the chain plane.

| kind | set by | meaning | ref1 / ref2 |
|---|---|---|---|
| 1 | the profile sheet (`ps_chains_to_sheet_bodies`) | start-cap edge (in the chain plane) | chain entity eptr / 0 |
| 4 (5, 6, 0x12) | `ps_sweep_sheet` for source kind 1 (2, 3, 0x10) | end-cap edge (the profile edge's swept copy) | chain entity eptr / 0 |
| 0x1f = 31 (0x20, 0x21, 0x2b) | same | side face swept from a chain entity | chain entity eptr / 0 |
| 0x13 = 19 | `ps_sweep_sheet` (0x8000013 for every edge without entinfo; bit 27 = refs to resolve) | lateral edge (swept from a profile vertex) | the records of its two faces (`ps_get_edge_faces`): the two side faces |
| 0x38 = 56 | the sheet / caps | start and end cap faces | 0 / 0 |
| 0x3b | `ps_sweep_sheet` for faces without entinfo | (not seen in data) | 1 or 2 / 0 |
| 0x18 = 24 | `FUN_18003e630` after the boolean (0x8000018) | an edge the boolean made (no name on it) | its two faces' final records (bit 27 resolved by `FUN_1802652b0`) |
| 0x2d = 45 / 0x33 = 51 | `FUN_18004b9b0` (tracking entries type 0x3844) | a piece of a split edge / face | the record the entity had before / 0 |
| 0x34 / 0 | `FUN_1802656b0` | face / edge without a name | 0 |

Counts confirm it: an Extrude of one closed chain of N entities has N x 19 + N x 4 + N x 1 + N x 31 + 2 x 56 records
(N side faces + 2 caps, 3N edges); a single circle gives 4, 1, 31, 56, 56 (no vertex, no side edge). For every
single-op solid the record count equals XT faces + edges (e.g. cube op 0: 18 = 6 + 12; tramming-rod 34 = 34).
Records of later ops may be consumed: sum over ops >= faces + edges of the final body.

### 3.2.1 Cut / Boss names (decoded 2026-11-18; decompiles decomp/solid_history/h12..h18, scripts ~/mastercam-re/work/occt/cutrec/)
`sld_extrude` 0x1800d5730 -> `FUN_1800d2c80` (single op) / `FUN_1800d38f0` (one op per group): (1) one tool body per sheet group, named
by `ps_sweep_sheet` as above; (2) `FUN_1800c6580` builds the **second list (op+0x60, n2)**: the tools' edges then faces, concatenated in
tool order and walked **backwards**, each named entity's record with kind | 0x10000000 (the entity's pointer now names that record; its
bit-27 refs resolved in place) - n2 is the reverse of the records a Create of the same chains gets (cube op 1: [56, 56, 31, 1, 4]);
(3) `FUN_18004a8f0(target)` snapshots the target's edges then faces with their record pointers; (4) `ps_boolean_cut` /
`ps_boolean_union` (`FUN_18003e630` -> PK_BODY_boolean_2; every result edge with no attribute gets 0x8000018 with refs = its two faces);
(5) `FUN_18004a4b0`; (6) `FUN_180265420` stores n3, `FUN_1802655b0` n2, `FUN_1802656b0` n1; (7) `FUN_180262b50` -> `FUN_180265240`.
- **n1 (op+0x44)**: every result edge, then every result face, whose record pointer is null or a tool record (bit 0x10000000): a surviving
  tool entity gets a copy of its tool record (kind & 0x7ffffff, same refs - so its kind-19 refs point at the op's own n2 records:
  7,229 / 7,229), an entity split into pieces gets 45 (edge) / 51 (face) per piece with ref1 = the old record (1,412 / 1,412 groups have
  >= 2 pieces), an edge with no history 24 (refs = faces: 4,979 to earlier ops' records, 6,317 to the op's own, never elsewhere). A
  target entity modified but not split keeps its record and is in no list (cube op 1: the caps stay 56).
- **n3 (op+0x80)**: the ids of records that were on the target before the op and are on no result entity after it (deleted, or the
  originals of split entities), pre-op order (edges then faces): 4,425 / 4,425 values are ids of earlier records; not cut-only (250 / 409
  Boss and 677 / 1,982 Cut ops have it).
- Ids: consecutive at 0x30 inside one list (one block) in 2,391 / 2,391 ops; op field = the op's id in 2,391 / 2,391.
- After load: `FUN_180265c40` turns saved refs into pointers through `FUN_18026a240` (searches every op's n1 and n2 by id; 0 if none);
  a two-ref kind with a saved ref 0 hits `_MCAssert` (McOperation.cpp line 0x40d). n3 values are converted the same way and
  `mc_op_clearAllColor` -> `FUN_180267b10` -> `FUN_180262e80` writes through every n3 pointer **without a null check**: an n3 id that does
  not resolve is [inferred] a crash - n3 must hold valid ids or be empty. Replay (`FUN_18026b6b0`) rebuilds all three lists and matches
  them to the stored ones by content (`FUN_1802645c0` / `FUN_18002abd0`: kind, op, refs, two-ref kinds in either order).
Order: the rules fix the order relative to Parasolid's PK_BODY_ask_edges / ask_faces order, which is NOT DECODED (no consumer traced
depends on it). Also NOT DECODED: the name of tracking type 0x3844, the order `ps_get_edge_faces` returns the two faces, how a loaded,
un-replayed solid gets its face / edge -> record links back before a new feature is added.

### 3.3 After loading
PK_PART_receive restores the bodies but **not** the mcEptrPtr pointers (null in the file), and the reader zeroes the
record ids (`FUN_180266b20`). The link face/edge -> record is rebuilt only when the history is replayed
(`FUN_18026b6b0` -> each op's regen, then `FUN_180265240` / `FUN_1802656b0`) - e.g. by a rollback for a toolpath's
solid chain (`sld_get_ToolP_Chains`, formats/mcam.md) or Regen. [inferred: so Mastercam itself works with a loaded,
un-replayed solid whose faces carry empty attributes; the records only matter once something replays.]

## 4. Regeneration

- **On open** (`sld_read_solids`): XT -> PK_PART_receive (`FUN_1800ce6e0`), ops read, `mc_op_updateToolEntPtrs`,
  op+9 = 1, solids whose ops file is missing / empty and not rolled back lose their ops file (`mc_delete_opsfile`);
  then `sld_regen_solids(0)` -> per solid `sld_regen_solid(eptr, 0)` -> `FUN_1802677f0(ops)`, which **replays only if
  the ops header byte +0x0c is != 0** (and the solid is not rolled back). **With 0 (all user parts) Mastercam trusts
  the stored XT and does not re-run the history.** Then `mc_add_solid_to_dialog` (Solids manager).
- **Replay** `FUN_18026b6b0`: from op index ops+0xa0, for each op: skip if vfunc 0x118 (active / not suppressed)
  says so, else vfunc 200 = the op's own regenerate (SldExtrudeOp -> `sld_extrude` with the stored P and chains),
  rename (`FUN_180265240`), stop at the first failure (sld 207 "Error reapplying operation. Restoring model state." /
  255 "... Regen not complete."; on failure the solid is rolled back to the last good op, ops+0x14 = that index).
- **Regen Solid / Regen All** (Solids manager): `sld_regen_solid(eptr, 1)` -> `FUN_18026c590(ops, 1)` sets the
  dirty byte, then the same replay. `sld_regen_solids(1)` also does this for solids that depend on each other
  (`FUN_18026b260`, boolean tool bodies).
- **The Solids manager's menu and handlers** (decoded 2026-12-17, branch tool-edit-fix; decomp/mastercam_solidsmgr.c, message map read from
  mastercam.dll): the context menu FUN_180230a10 greys **Regen Solid** (0x8115) only when no row is under the click or the row's solid is a
  Boolean's tool solid (`mc_opfile_isTool`); **Regen All Solids** (0x81b2) is always enabled. 0x81b2 -> FUN_180231d30 -> `sld_regen_solids(0)`:
  each solid with `sld_regen_solid(eptr, 0)`, so only histories whose header byte +0x0c is set are replayed (a part just read: none - nothing
  happens). 0x8115 -> FUN_180231d60: for each selected row the solid (a solid row; an op row -> FUN_180233700 walks up to its solid) ->
  `sld_regen_solid(eptr, 1)` (dirty byte set, the history replayed; the toolpaths that use the solid re-checked, 10.1).
  Ported (core_ui cui_extrude.c sm_menu / sm_regen_solid / sm_regen_all, cui_pedit.c `pe_regen_solid`, Qt managers.cpp passes the part solid's
  index for its rows): Regen Solid on a part solid = the stored history replayed as an edit's OK replays it (pe_commit_raw with nothing changed:
  sld_names replay, the XT and history replaced, one undo step, the solids that use it rebuilt, toolpaths re-checked); a history this program
  cannot replay is refused with the reason in a message "The solid was not regenerated: ..." (the op kinds 10.7-10.15 list; ours - Mastercam's
  own failure path is sld 255 / the rollback above). Regen All Solids (user decision SR-1, as Mastercam): only the solids whose "needs regen"
  byte is set. What sets it in Mastercam (FUN_18026c590(ops, 1) / ops +0x0c = 1): sld_regen_solid(eptr, 1); an op whose replay failed
  (SldExtrudeOp FUN_18027c0c0, decomp/sld_regen/extrude_regen.c l.89; FUN_1802677f0 clears the byte only after a replay that completes); an op
  edit (solidthk FUN_180287c20 / FUN_18028c430, sld_trimdraft FUN_1802917a0 ...); an entity an op uses rewritten (replace_ent ->
  mc_op_modify_entity -> FUN_18026d5e0, op vfunc 0x50) or deleted (delete_ent -> mc_op_delete_entity -> FUN_18026b340, op vfunc 0x30);
  FUN_18026bbb0 / FUN_18026d820 (mc_reset_invalid_eptrs). Here: a part solid's Solid.regen (as read; set by pe_regen_solid, cleared when the
  replay completes); the solids made here: feat_fail (a failed op) or feat_mark (cui_feat.c sld_mark_ent, from dirty_ent_users = the rewrite and
  ent_off = the delete). A marked session solid is replayed with solids_rebuild, which replays all the session's features (ours: one history).
  NOT PORTED: the rewrite / delete mark on a part solid's op (its chains are not followed to F.ents here); a part solid's Solid.regen set here is
  not written by the save (the stored ops block is written as read).
  Until 2026-12-17 both items were greyed on a part solid's rows ("Regen Solid" always, "Regen All Solids" without features made here).
  Test tools/tests/tool_edit_test.sh (TUTORIAL #1 TURNING TOOLPATHS: solid 20 replayed, the same box; solid 1 = a tool solid, greyed).
- **The failure, decoded 2026-12-11/12** (`FUN_1802677f0`, decomp/solid_history/h1_read_save_regen.c l.1048-1180; replay `FUN_18026b6b0`,
  h5_postload_replay.c l.186-330): the replay loop runs `do { .. op vfunc 200 .. } while (ok)` - it stops at the first op that fails; the op's own
  regen shows its box first (SldExtrudeOp FUN_18027c0c0: sld 288 "Problem regenerating chain.", caption 201). Then, Regen (param_2 = 1):
  `message_box_ok(0xff = sld 255, 0xc9 = 201)`; the first op with op +0xa set = k; **k < 1: the body is deleted** (PK_ENTITY_delete, the solid's body
  tag 0, rewrite_ent: the solid entity stays with its ops); else the model is rolled back to the mark taken before the regen (FUN_18004f660) and
  ops +0x14 = k. Load (param_2 = 0): `message_box_ok(0xcf = sld 207, 201)`, rolled back to the mark, op k's +0xa set.
  Ported (cui_feat.c `solids_rebuild`, 2026-12-12 branch vid-solids): a solid's replay stops at its first failed op (later ops "not-replayed"),
  the op's box then sld 255 (207 while a project is read); a failed first op leaves the solid listed without a body (solid25.h `nobody`, the Solids
  manager keeps its rows; not drawn / picked / written); a later one puts back the body as it was before the regen (the mark). The Solids
  manager (2nd pass): "Stop Op" (HistDlg_addStop) after the last op of a solid made here, or before the failed op k when the Regen rolled it back
  (ops +0x14 = k; cui_feat.c feat_stop; not on a project read: there +0x14 is not set); ops at / past it get the not-editable image (FUN_180233ca0);
  the failed op gets the invalid overlay 139 (HistDlg_setOpFlags, op +0xa); no dirty overlay (op +9 is set only by a load). Moving the bar on a
  solid made here is not ported (the row acts as its solid). A Regen after a rollback replays all the ops again (what Mastercam's replay does
  from a rolled-back position is NOT DECODED). `smrows` prints " failed" / " not-replayed" / " no-body", "Stop Op" only when rolled back,
  " overlay <image>" (ours, tests). A solid without a body is not written by a save (cui_sldsave.c: "writing a solid with its ops and no body is
  NOT DECODED", in the save message), not exported, picked, snapped, chained, meshed for stock or verify (BODY_GONE).
- **A new op does not replay the history** (the Extrude app's OK -> sld_extrude on the target's current body, decomp/extrude/b1.c; Fillet /
  Chamfer the same): an op whose chain geometry changed is only marked (replace_ent -> mc_op_test_and_modify_entity) until the solid is
  regenerated. Until 2026-12-12 this program replayed every op after each new one, so a broken chain under the first op (e.g. a rectangle line
  deleted after its Extrude) took the whole body away at the next op. Now `feats_commit` keeps the bodies the new op was made on; the undo record
  keeps the bodies before / after it, so Undo / Redo give them back without a replay. The same rule (2026-12-12 2nd pass, cui_feat.c
  `feats_apply_pushed` + `feats_snap_take` / `feats_snap_finish` / `feats_pack_undo`) for the other paths that add a feature: the Bounding Box's
  Block / Cylinder (cui_bbox.c bb_live_final; Mastercam's FUN_1801f46b0 family makes the primitive with sld_basic_primitive on its own body),
  Solids > Simple (cui_surf.c; sld_new_primitive), the Delete of a solid made here (cui_sel.c sld_body_delete_selected = sld_delete: the solid
  entity and its ops file go, the other solids are not touched) and Model Prep's take-over of a solid made here (cui_modelprep.c
  body_delete_feat / mp_undo). From Surfaces (sld_do_stitching) and Thicken (sld_new_thicken) make part solids (F.solids) and never replayed
  the session history. Scenes vid_bbox_noreplay, vid_prim_del_noreplay (red on master: body 0 went away at the Block).
- **Undo of a solid op** (decoded 2026-12-12 from mccore, Ghidra `mccore` project: UndoTransCommit 0x1802dfec0, FUN_1802df6b0, FUN_1802dfa50,
  FUN_1802e2430, FUN_1802e3880; decomp/align/core_undo.c / core_undo_str.c): the Extrude app wraps its build in UndoTransStart / UndoTransCommit
  (decomp/extrude/b2.c l.2540-2552), one undo step. The step keeps the entities the op made (kind 1 / 2 records, list +0x40) and the whole
  0x2938-byte records of the entities it changed (kind 3, list +0x50), the SOLID_ID entity among them; Undo writes the old record back
  (FUN_1802e2430: rewrite_ent(old, 2), the current one kept for Redo) and then FUN_1802e3880 calls `sld_regen_solid(eptr, 0)` for the solid
  entities of its records - which replays only when the ops header dirty byte is set (FUN_1802677f0 param_2 0), so after a good op nothing is
  replayed: the solid comes back as it was, as our snapshot does. `UndoSolidTransStart` (0x1802dfe80) marks the transaction +0x10 = 1; its
  commit only drops it (FUN_1802df6b0 frees the transaction, FUN_1802df620 brings back the outer one): such an op leaves no undo step.
  NOT DECODED: how the McOpsFile and the Parasolid body follow the restored record (no sld hook found in the undo path; `sld_op_undo`
  0x1800c1b60, which would delete the new ops (FUN_180267ed0) and regenerate, has no caller in any Mastercam DLL - checked by import and
  string search). Ours keeps the bodies + ops snapshot (same visible result; no replay).
- **Rollback** `FUN_18026c170`: sets SOLID_ID+0x70 bit 4, replays to the given op.
- **Transform** (occt_3d_plan T.1): `sld_xform_solid` transforms each op's parameters and regenerates.
- **No history / brick**: `mc_is_entity_a_brick` = the ops file has exactly 1 op and it is type 0xe (SldBodyOp).
  Import (`sld_convert_CArray_tags_to_mc_ents` -> `mc_create_body_op`) and **Remove History**
  (`sld_remove_history_task`: prompt sld 808, confirm 982 / 983 "Some toolpaths will require geometry
  re-selection..."; `FUN_1800fa860`: PK_ENTITY_copy_2 with tracking, a new solid via sld_convert_tags_to_mc_ents,
  attributes / name / level copied, `idnSwap`, the old solid deleted, face / edge identifiers mapped with
  PK_ENTITY_ask_identifier / PK_PART_find_entity_by_ident) produce such a solid: one Body op holding the XT.

## 5. Writer design (what to emit for a solid made in apprenticeCAM)

All in a 64-bit X9 file (.mcx-9 major 0x12 -> solid ver 0x1a) - the format of every user part; Mastercam 2017 opens
X9 parts (it accepts solid ver 2..0x1c). For a 2017 .mcam: ver 0x1c, name trailer 0x100 bytes, transmit
version 0x118 (Parasolid 28) - our XT is schema 26105 / 27.0, which [inferred] Parasolid 28 still receives.

### 5.1 One Extrude (Create) solid with history
1. **Wireframe**: the chain's lines / arcs as normal DB entities (they already exist when the user chained them); note
   their eptrs E_i (unique, 16-aligned, formats/mcam_write.md section 3).
2. **SOLID_ID record** (section 12, DB order with the geometry), len 0x100: class 0x10000, colour / level, eptr S,
   time, new idn, +0x48 stamp copied from an existing SOLID_ID (`12 41 00 01 05 01`), +0x68 0, +0x70 u16 1,
   +0x78 / +0x90 bbox (part units), +0xa8 N (unused solid id: max existing + 1 [inferred: the reader only matches
   ids]), rest 0.
3. **Section 13**: `u32 0x16c`, SOLIDXMT (class 0x20000, +0x48 0x12, +0x49 0x1a, +0x68 "sld_N", +0x168 size), the XT
   (task A writer; header KEY=sld_N, FILE=SLD_N.X_B, present in all 108 user XT headers),
   `u32 N`, `char[0x40]` name (zeros, or the solid's name).
4. **Ops header**: `u8 0` (trust our XT) **or 1** (make Mastercam replay the Extrude with its own Parasolid on open -
   then our XT only has to be valid; untested, no user file has it), `u8 1` (NOT DECODED; 90 of 108 have 1), `u32 N`,
   `u32 1`, `u64 S`, `u32 1`.
5. **Op**: `u32 2`, `u32 size`, then base: `i32 n1` + McEptr records (below), `i32 0`, `i32 0`, `u16 8` "Extrude\0",
   `u8 0 x4`, `u32 0`, `u64 S`, `u32 0` (op id), `u32 2`, `u32 0x1a`, `u8 0`, `u8 12`; McChainOp: `u8 0`, `i32 nch`,
   `i32 count[]`, `i32 0 x nch`, eptrs, `u8 0 x nch`, `u8 0 x nch`, reversed flags; P (0x70 bytes: type 0, target 0,
   method, distance, vector, bools, draft angle 5 deg in rad, thin 1.0 / 1.0 metric (inch: formats/extrude.md 2.4),
   padding 0); `i32 0`; per chain 0x60: direction + plane (origin, normal, x axis).
   Size check: cube op 0 = 736 (base, 18 records) + 51 + 112 + 4 + 96 = 999 bytes = the stored size.
6. **McEptr records**: one per face and edge of the result, kinds per 3.2 (1 / 4 / 31 per chain entity with ref1 =
   E_i, 19 per vertex of the profile with refs = the two kind-31 records meeting there, 56 x 2 for the caps), op id 0,
   ids = any unique 16-aligned values (e.g. a fake address base + 0x30 k). Alternative: n1 = 0 ([inferred] valid -
   the records are rebuilt by any replay; nothing references them until a toolpath or a later op does).

### 5.2 Extrude Cut / Boss on it
Same op layout with type 0 / 1, P type 1 / 2, P+0x08 target = S, op id k, header counts k + 1; the second record list
and the kind 24 / 45 records of a cut are NOT DECODED well enough to synthesise - write n1 = n2 = 0 for cuts and/or
set the dirty byte so Mastercam regenerates (needs a test on Windows).

### 5.3 Brick (no history)
(Superseded 2026-11-19 by formats/solid_import_save.md, which decodes the Body op: name "", records kind 0 / 0x34 per edge / face, the op XT.)
SOLID_ID + SOLIDXMT + XT as above, ops header (`u8 0, u8 ?, N, 1, S, 1`), one op type 0xe: base (records: one per
face / edge, kind 0x34 / 0 when un-named per `FUN_1802656b0`, or n1 = 0), name [NOT DECODED: the Body op's default
name], then `u32 xt_size` + the XT again. The other way, an empty ops block (count 0), makes the reader delete the
ops file (`sld_read_solids`: "ops == 0 or (not rolled back and count < 1) -> mc_delete_opsfile"): [inferred] then a
plain solid without any history - also acceptable, but not what Mastercam itself writes.

### 5.4 What must be copied / what can be zero
Copy: SOLID_ID +0x48 stamp, op+0x41 = 12, op version 0x1a, draft angle default. Zero: SOLIDXMT padding, SOLID_ID
+0x68 / +0xb0.., op flags, McEptr x28 / bytes, trim faces, chain xc0 / xa8.

## 6. NOT DECODED
- ops header byte +0x0e; op+0xb / +0xc / +0x10 / +0x40 / +0x41 (=12); the per-op u64 list op+0x80 (cuts only).
- McChainOp xa0 per chain: equals the first entity's reversed flag in all data (8), its setter NOT DECODED.
- McEptr record order inside a kind group (Parasolid's ask_edges / ask_faces order); tracking type 0x3844's name (3.2.1). The Cut / Boss
  lists, kinds 0x18 / 0x2d / 0x33 and the n3 list are decoded since 2026-11-18 (3.2.1).
- Parasolid token names (0x138c, 0x138a, 0x7d2, 0x7d3, 0x1389, 0x16ae, 0x170d, 0x1715).
- Readers of Boolean, Fillet, Chamfer, Revolve, Sweep, Loft, Primitive, Shell, Draft, Trim, Thicken, Pattern, FXF,
  FBM ops (dumped, no data); SldToolPOp's sub-object `FUN_180278610`; the Sweep class name.
- What Mastercam does with a dirty byte of 1 on open in practice, and with n1 = 0 records (no Windows / Wine here).
- How the Solids manager's suppressed state is stored (vfunc 0x118 source field).

## 7. Internet sample parts and the serialiser (added 2026-10-23, task A/C agent)

The sample parts arrived after section 2 was written: `<mastercam-samples>/net` (read-only;
1364 part files, 820 solids extracted to `~/mastercam-re/work/occt/netx/`). Census with tools/sld_hist.py
(`netx/opcensus.py`, `opcensus.txt`; "parsed" = the class has a reader here):

| op | count | files | status |
|---|--:|--:|---|
| Extrude Cut / Extrude Boss / Extrude | 1329 / 388 / 364 | 152 / 96 / 181 | parsed |
| Body (brick) | 334 | 77 | parsed |
| Fillet | 823 | 65 | NOT DECODED (data now available) |
| Revolve Cut / Revolve | 94 / 68 | 18 / 39 | NOT DECODED |
| Chamfer | 65 | 45 | NOT DECODED |
| Boolean Add / Remove | 53 / 33 | 26 / 11 | NOT DECODED |
| Toolpath | 31 | 18 | parsed |
| types 30 / 31 / 34 / 35, Sphere, Loft Boss, Draft Face, Shell, Torus, Block, Trim, Sweep (Cut), Cone, Cylinder | 3..21 each | | NOT DECODED |

Op versions seen: 8 .. 31 (SOLIDXMT solid ver 0x16 / 0x1a / 0x1c / 0x1f / 0x33); the ops header dirty byte is 0 in
every one of the 807 solids read.

Serialiser `viewer/occt/sld_ops.py` (inverse of the readers above): **all 295 extrude ops of the user parts and all
2,081 parsed extrude ops of the samples re-serialise byte-identical**; `spec` / `splice` / `addsolid` write solids
into a copy of a part (formats/occt_xt.md section 6: the end-to-end proof and what to check in Mastercam).

## 8. The writer here (2026-11-18, user decision SOL-1; viewer/sld_ops.c, core_ui cui_sldsave.c, mcam_saveops.c, viewer/occt_solid.cpp)

A solid made by Solids > Extrude (now on OpenCASCADE, formats/extrude.md 7) is written into the part as Mastercam does, at every part
save (File > Save As part, `qc_save_part`): SOLID_ID with the geometry, SOLIDXMT + XT + trailer + McOpsFile in section 13.

| item | written | source |
|---|---|---|
| version | X9 part: SOLIDXMT +0x48 0x12, +0x49 0x1a, op version 0x1a, XT SCH_2700142_26105; 2017 part: 0x13, 0x1c, 0x1c, SCH_2800143_28002 | sld_save_solids' table; corpus: 386 X9 / 394 2017 SOLIDXMT records, the newest ops of 2017 files carry version 28 (15 ops) |
| SOLID_ID | `head()` as the new geometry (sel 0x81, colour / level, attributes), +0x68 0, +0x70 u16 1, +0x78 / +0x90 box, +0xa8 N; len 0x100 | 1.1; survey of the 108 user records (+0x70 is 1 / 3 / 0x21 / 0x23 there; 1 = `sld_init_solid_ent`) |
| box | OCCT's tight box converted as Parasolid's: (v / scale) x scale - test-cube's -5.000000000000001 is -0.005 m x 1000 | `sld_compute_bbox` (ps_get_body_bbox in metres); the tightness of PK's box is NOT DECODED (planar prisms: exact either way) |
| N | the largest solid id of the part + 1 (0 in a part without solids) | the reader only matches ids (5.1) [inferred] |
| colour / level | the solid colour (config 5052) and the main level when the body was created (ExFeat.level / color; older projects: at the save) | SOL-5d: dbput_solid mccore 0x1802da1a0 -> store_ent(.., *solidColor_exref, main_level, main_attrib) (h19_dbput_solid.c). The attributes (+0x10..+0x1f) come from main_attrib there; here head()'s defaults (NOT PORTED: 88 / 108 user records have point style 6) |
| ops header | +0x0c 0 (Mastercam trusts the XT), +0x0e = the Solids manager row's open state, N, position = op count, eptr | 2.1; 807 / 807 corpus solids have 0 |
| op base | n1 / n2 / n3 from the kernel's names (3.2.1), name = the panel name, flags 0, op id k, type, version, +0x40 0, +0x41 12 | 2,988 / 2,988 corpus extrude ops have 0 / 12 |
| ids | 0x10000000 + op << 22 + list << 21 + 0x30 i (unique, 0x30 apart in a list) | ours (any unique values: `FUN_18026a240` matches ids) |
| McChainOp | chains of the op (Create / per-group op: the group's root loop then its holes; single op: every chain of the feature), +0x90 0, **xa0[c] = the chain's first entity's reversed flag**, xc0 / xa8 0, entity eptrs, reversed flags | xa0: 2,894 / 2,894 corpus chains (its setter NOT DECODED); xc0 / xa8 0 in all |
| P | the feature's SLD_EXTRUDE_PARAMS; vector = the first chain's direction; Cut / Boss target = the solid's own eptr; draft angle in radians; padding 0 | 2.5; 187 / 187 user cuts; padding 0 in 7,375 / 7,375 user bytes |
| chain data | direction + the Top plane (0,0,0 / 0,0,1 / 1,0,0); a -Z direction as -(0,0,1) = (-0.0, -0.0, -1.0) | 311 / 311 user chain records; test-cube's -0.0 |

**Refused** (the save writes the part without the solid and says why): bodies whose op names are NOT DECODED - Both directions, Draft,
Thin wall (their sweep / boolean / thicken naming was not traced), primitives with a start / end angle (formats/solid_primitive_save.md 2; full primitives are written since 2026-11-28), and any later op on such a body.
Solids of the part itself are written as stored (no op of this program changes them yet: Cut / Boss target bodies made here only).

**Proofs** (all against Mastercam-written data; Mastercam itself cannot run here, so no written file has been opened in Mastercam):
- `tools/tests/sld_ops_test.sh`: the C reader / writer re-serialises **2,988 / 2,988** corpus extrude ops and **1,150 / 1,150** whole ops
  blocks byte-identical (user parts 295 / 295 and 108 / 108); 14 solids of pre-0x19 layouts are not read.
- `tools/tests/sld_replay_test.sh`: every user solid's stored history replayed by the OCCT kernel (exact chains from the part, P, chain
  data): **277 / 295 ops make the same names as Mastercam stored** (kinds of n1 / n2 as multisets, the chain entities they name, the kinds
  their record refs point at, the n3 count); the 18 others are BRACKET4 x2 / buckle-v6, v7, v9, v9-back, v12 / NAKTO ops where OCCT splits
  faces / edges Parasolid's boolean keeps whole or merges (extra 45 / 51 pieces, n3 +2) - the face counts differ the same way (occt_xt.md 5).
  Volumes: 83 / 108 solids equal to 1e-9, the 25 buckle-v* differ by <= 6e-5 relative (chain gaps, occt_xt.md 5).
- `tools/tests/sld_kernel_test.sh`: the Create names of a square [19 x 4, 4 x 4, 1 x 4 | 31 x 4, 56, 56] and a circle [4, 1 | 31, 56, 56], a
  through-all cut of the circle n1 [24, 1, 31] / n2 [56, 56, 31, 1, 4] - exactly test-cube's stored op 1.
- solid_compare scenes `sv_*`: a new part with a solid (2017), a solid added to a copy of test-cube-10mm (X9), an edited op regenerated and
  saved, a refused draft; each written part is read back by tools/sld_hist.py (golden *.sldhist), reopened in the app (part solid +
  history rows), and its history replays to the stored XT (sld_replay_test).

## 9. Double-click in the Solids manager (2026-11-29; user: "when I double-click a solid that has been extruded I should be able to modify the properties of the extrude")
Source: mastercam.dll, the history tree's MFC message map at .rdata 0x1805f5d20 (read from the image: 32-byte AFX_MSGMAP_ENTRY records,
`WM_LBUTTONDBLCLK` 0x203 -> `FUN_1802304c0`; there is no reflected `NM_DBLCLK`); decompiles decomp/sldtree/sldmgr_dbl.c (headless Ghidra
mc2017, FUN_18022d2b0 / FUN_18022fea0 / FUN_18022d320 / FUN_18022cf20 and callees) and decomp/mastercam_solidsmgr.c (FUN_1802304c0,
FUN_180234030, the item kinds of FUN_180232f40 / FUN_1802326e0 / FUN_180232d00).
- `FUN_1802304c0`: clears the drag flag (+0x408), calls `Ordinal_3662` with the message (the tree control's own handling first: a row
  with children expands / collapses - the Qt tree does this by itself, expandsOnDoubleClick), then `FUN_18022d2b0(this, point)`.
- `FUN_18022d2b0`: the item under the point (CTreeCtrl::HitTest, Ordinal_7490) and its item data (Ordinal_5493); item kind 1 = solid,
  2 = op, 3 = "Stop Op". Kinds 1 and 3: nothing. Kind 2: only when `mc_op_isEditable(solid, op index)` -> `FUN_18022d320`.
- `FUN_18022d320` = the routine of the menu's Edit Parameters (command 0x8118 -> `FUN_18022fea0` -> the same `FUN_18022d320` on the
  selected op row): `FUN_180234030(1)` (no tree drag pending at +0x420, `sld_solids_ok(1)`), `ps_reset_all_hilights`,
  `mc_op_modifyOpParams(solid, op index)`, `FUN_18022db10(1)` (row images), `update_graphics(1, 1)`.
So a double-click on an editable op row is Edit Parameters, for every op type mc_op_modifyOpParams handles.
Ported (core_ui `sm_dblclk`, Qt managers.cpp SolidsManager itemDoubleClicked): a feature row made here (row kind 2) runs the menu's
Edit Parameters when the menu enables it - Extrude / Revolve / Sweep / Loft (ex_edit), the fillet-panel ops (fl_edit: Constant /
Variable / Face to Face Fillet, Chamfers, Boolean, Trim, Draft, Pattern, Shell) and the Solids > Simple primitives (geo_prim_edit).
An op of a part's solid (row kind 4): section 10 (stored Extrude / Cut / Boss). NOT PORTED:
the Bounding Box panel's Block / Cylinder (its modify mode), ps_reset_all_hilights' own effect (the edits clear their selections).
Test: solid_scenes.txt `sm_dblclk_*` (real double-click events on the rows, positions printed by the `smrowpos` step).

## 10. Editing an op of a part solid (2026-11-29, user decision SPE-1; core_ui cui_pedit.c, mcam_saveops.c)
Mastercam: section 9's double-click and the menu's Edit Parameters both call `mc_op_modifyOpParams(solid, op index)`; a stored op is the
solid's McOperation as any other, so for an SldExtrudeOp it is the Extrude command in edit mode (SolidsExtrudeApp with the op, app+0x20 = 1,
slot 1 FUN_1800dec40 loads P, the chains and the chain data - formats/extrude.md 1.7). After the edit the history is replayed
(`FUN_18026b6b0`, section 4: each op's regenerate, the replayed records matched to the stored ones by content) and the save writes the solid
as every solid (`sld_save_solids` -> `FUN_1800c6d20`: SOLIDXMT, the XT of the current body, u32 N + the name, the McOpsFile; header +0x0c
stays 0). The record ids are save-time tokens (3.2.1 "Ids"; resolved by value, FUN_18026a240), so when the replay gives the same names the
stored records are written as they are.
Ported (stored Extrude / Cut / Boss):
- Edit Parameters (row kind 4, greyed unless the op can be edited here) and the double-click load the stored op into the Extrude panel
  (`pe_feat`: P -> the panel values, draft angle radians -> degrees as FUN_1801308a0; the chains from the op's entity eptrs + reversed flags;
  per chain its direction from SLD_EXT_CHAIN_DATA +0). The command runs in edit mode (ex_edit_idx = EX_PE_IDX).
- Preview / OK: the stored history replayed on OpenCASCADE (viewer/sld_names.cpp, SS-5) with the edited op's P bytes patched in the ops
  block (only the fields of SLD_EXTRUDE_PARAMS; padding and target as stored). Accepted only when every replayed op's names equal the stored
  ones - n1, n2 and the removed-records list n3 (`sld_names_make_raw` strict). Then the solid's XT = the replayed body's (occt_xt, key = the
  solid's name, Parasolid 27 / 28 by the solid version 0x1a / 0x1c) and its ops block = the patched one; one undo step (U_PEDIT). OK with
  unchanged values does not rebuild (FUN_180130490, as for a new op). Apply ends the edit like OK (ours: no new op on a part solid).
- Save (`mcam_saveops.c`): the SOLIDXMT record's +0x168 = the new XT size, the tail = the new XT + the stored trailer (N, name) + the edited
  ops block; the SOLID_ID record's box (+0x78 / +0x90) = the replayed body's box (as for a solid made here). Everything else as stored.
  A whole-body SldToolPOp appended by the same save (SS-4) is appended to the rebuilt tail.
- Project (.mcamui, ours): SOLIDHIST sld_N bytes + OH hex lines = the edited ops block; the reader replays it (pe_load_ops).
Refused with the reason (the edit stays open / the item greyed; NOT PORTED):
- a solid whose stored history does not replay here with the stored names (formats/surface_selection.md 7.9) - e.g. BRACKET4;
- (since SPE-2 item 2, 10.2: an edit that changes the records is written as the replay makes them; refused only when a toolpath face pick names a removed record);
- changing the op's type, its chains or a chain's direction (the op type, the chain records and SLD_EXT_CHAIN_DATA would change);
- ops other than Extrude / Cut / Boss, Constant Fillet and Chamfer (10.3); solid versions other than 0x1a / 0x1c.
Toolpaths that use the edited solid: 10.1. Tests: solid_scenes.txt `pe_*`
(test-cube-10mm: Extrude 6 -> 20 saved and reopened,
undo / redo, unchanged OK, project round trip, a real double-click; refusals: the Cut to a Distance, a type change, BRACKET4).

### 10.1 Toolpaths after an edit (SPE-2 item 3; decomp/sld_regen/regen_rename.c, decomp/dirty/core_tooldirty.c)
The replay FUN_18026b6b0 regenerates every active op (vfunc 0x118 active, then vfunc 200). An SldToolPOp's regenerate (FUN_18028f030) re-resolves
its stored face lists through FUN_180269310 - one that does not resolve sets op +9 / +0xa and shows sld 307 - and then, with op +0x16c set (its
ctor FUN_18028c700 sets 1), calls mccore `list_op_check_ent(solid entity, its eptr, op +0xf4)`. For a SOLID_ID that function skips the
geometry compare and takes every op with a TP record of the solid (CAssocUtils::GetOperationsByGeometry -> GetToolpathEntitiesByGeometry; the op
id argument only matters for -2), setting op +0x94 = 1 (+0x97 = 0, +0xac4 = 1) on each op not dirty yet. The replay ends with
`list_op_check_ent(solid, eptr, -2)`, whose -2 branch only takes FBM ops, and `list_op_check_ent_md_solid_stock_components`.
`sld_regen_solid` additionally runs FUN_18029f5a0 (stock-model ops 0x8b: mark_stockmodel_dirty + mark_op_dependents) when an op is dirty.
Ported (cui_pedit.c pe_dirty_toolpaths after an OK): a history with an active toolpath op dirties every op using the solid (cui_dirty.c
dirty_solid_users; it now also takes an op taken over here whose own references do not name the solid but whose stored TP records do, as
GetOperationsByGeometry reads the TP records). NOT PORTED: the opcode 0x88 / FBM / 0x8b special cases, the -2 FBM pass, the stock-model
pass. Test: op_scenes.txt `pe_toolpath_dirty` (test-cube with a Raster on a side face, saved, reopened, regenerated: no op dirty; Extrude
6 -> 12: op 5 dirty; regenerated again: clean).
**A NEW op (2026-12-18, video-7V3-b).** sld_fillet / sld_chamfer / sld_thicken / sld_extrude on an existing solid do not replay: the op is
made on the body and added by `FUN_180262b50` -> `FUN_180267170` (McOpsFile add, decomp/sld_regen/regen_rename.c l.1102-1222). Its index is
`FUN_180268fd0` (decomp/mcgeomsld_basic_primitive.c): the active count (ops +0x14), stepped back over the trailing toolpath ops
(mc_opType_is_toolpath) when `sldAddBeforeToolp` (config 8000 "Add new operations before trailing toolpath operations?", reader case 8000
decomp/mccore_wfhighlight.c l.11-12; initial value 1, mcgeomsld .data 0x1803baa63); a toolpath op itself goes in at the active count, so the
SldToolPOps (one per solid chain, sld_chains_to_new_tp_ops) trail. After the insert every later op gets its index (FUN_1802654e0 on its
records), HistDlg_updateOps, and each active toolpath op after the insert is regenerated (vfunc 200 = FUN_18028f030; a failure sets the
file's +0xc): list_op_check_ent as above - every op using the solid goes dirty. Then HistDlg_addOp; a sheet solid: every op group's ops get
vfunc +0x28 (not read); `list_op_check_ent(solid, eptr, -2)` (FBM only). So with 8000 = n (or no chain on the solid) a new op dirties no
toolpath. Ported: cui_pedit.c pe_new_regen (a part solid's new Fillet / Chamfer / Thicken: the trailing SldToolPOps counted before the
append) and cui_dirty.c dirty_after_new_sld_op (feats_commit: a body made here with a chain picked on it). NOT PORTED: the insert position
itself (our block keeps the new op last) and FUN_1802654e0's renumbering. Tests: solid_scenes.txt newfeat_dirty_8000y / _8000n.

### 10.2 An edit that changes the records (SPE-2 item 2; decomp/sld_regen/regen_rename.c)
`FUN_180265240` is not a renaming: after an op's regenerate it resolves the op's bit-27 records (kinds 0x13-0x1e / 0x3f / 0x53 / 0x54: both refs,
0x2f-0x32 / 0x55: ref1) from Parasolid tags to the records on those entities (FUN_180030a10 -> FUN_180049740) and clears the bit. The records
change in the replay itself: `FUN_18026b6b0` (the replay) runs, per active op, vfunc 200 (the op's regenerate makes its lists anew with its
own naming, 3.2 / 3.2.1), then FUN_180265240, then `FUN_1802645c0`: per list (the stored n1 against the new n1, the stored n2 against the new
n2) each stored record not gone takes the FIRST new record not yet taken whose content equals it - `FUN_18002abd0`: same kind and op id;
entity kinds (1-0x12, 0x1f-0x27, 0x2b, 0x2c) by ref1's value; two-ref kinds (0x13-0x1e, 0x28-0x2a, 0x3f, 0x42, 0x53, 0x54) recursively, the
refs in either order; split pieces (0x2d-0x33, 0x3d, 0x3e, 0x41, 0x43, 0x44) by their parent record recursively; 0x3b / 0x3c by ref1's value;
0x55 ref1 recursively + ref2's value; every other kind (0x34, 0x38 ...) by kind and op only - and the two are linked (+0x20 both ways); a
stored record with no match gets +0x28 |= 2 (gone). The op keeps the new lists. The replay ends with FUN_18026d920 / FUN_18026df90 /
FUN_18026bc40 (not read) and the list_op_check_ent calls of 10.1. The record ids written are their save-time addresses (3.2.1), so a writer
only needs unique ids consistent with the refs.
Ported (viewer/sld_names.cpp sld_names_rewrite, used by cui_pedit.c when the strict replay of an edit fails): the edited history replayed
without the name check; per replayed op the stored records matched to the replayed ones as FUN_1802645c0 does (our content compare = the
signature of 9 / SS-5: kind, op id, refs recursively, two-ref kinds unordered - the same classes as FUN_18002abd0); a matched record keeps its
stored id, a new one gets an id above every stored id (ours, 0x30 apart); refs to records -> those ids, to entities -> eptrs; n3 from the
replay. An op whose replayed lists equal its stored ones keeps them as stored (order included: Parasolid's order within a list is NOT DECODED,
so ours would only differ by it). The rewritten block must then replay strictly with its own names; the solid takes it (op index rebuilt,
mcam_solid_reindex). Refused (NOT PORTED): a toolpath op's face pick (SldToolPOp face list) naming a gone record - Mastercam's SldToolPOp
regen marks that op invalid with sld 307 (FUN_18028f030); how its list is written afterwards is not traced. Test: solid `pe_cube_cut_dist`
(test-cube's Through all Cut -> Distance 3: op 0 written as stored, op 1's n1 = [1, 4, 31, 56] - the floor face and its edge new ids, the
through-cut's kind-24 edge gone - saved, reopened, replays).

### 10.3 A stored Constant Fillet / Chamfer op (SPE-2 item 1; core_ui cui_fillet.c fl_edit_part, cui_pedit.c)
Mastercam: mc_op_modifyOpParams on an SldFilletOp / SldChamferOp = its slot 27 (FUN_180280ab0 -> SolidConstantFilletWithUI / the chamfer command)
with the op: the op's P and name, its McSldEntOp picks (list A faces, list B edges: record ids + box centres; op+0x90 the whole body) resolved
on the body as it is before the op (sld_array_pick_in_body; FUN_180269310 by name, ties by the nearest box centre; entries that do not resolve
are dropped, FUN_180276390) - as for an op made in the session (fl_edit, formats/solid_fillet.md).
Ported: Edit Parameters / the double-click on a stored Constant Fillet (SLD_FILLET_PARAMS P+0 = 0) or Chamfer op of a part solid that replays
open the fillet / chamfer panel in edit mode (fl_edit_idx = FL_PE_IDX): the P values (fillet radius / overflow / mitered / propagate; chamfer
type / d1 / d2 / +0x18 / +0x19 - the last two as cui_sldsave.c's [ASSUMED] mitered / propagate), the name, the picks resolved on the body
before the op (the stored history replayed up to it, pe_body_before + sld_names_of_id_pt) and drawn there. Preview / OK patch the op's P
bytes in place (SldOp.p_off; the padding as stored) and replay the whole history (10, with 10.2's rewrite when the names change); one undo
step; the toolpaths as 10.1; save / project / reopen as 10. OK with unchanged values does not rebuild (FUN_1801290f0). The SOL-F1 refusal
(Propagate off) does not apply: the edit is a replay, under the SS-5 replay-only rule (accepted only when the replayed names equal the stored
ones / the rewrite replays with its own).
Refused (NOT PORTED): changing the picks (Add / Reselect: the McSldEntOp lists would change), Variable / Face to Face Fillet ops.
Tests (solid_scenes.txt): `pe_cham_d3` (DRAWING3 2017 One-Distance Chamfer 0.025 -> 0.05, saved, reopened), `pe_cham_tm` (Thread Milling
chamfer 0.375 -> 0.2, undo / redo, saved, reopened), `pe_fillet_own` (a part this program wrote with a Constant Fillet, reopened: 2 -> 4,
saved, reopened - no Mastercam-written part here has a replayable fillet: the corpus solids that replay with picks are DRAWING3, SOLID_CHAMFER,
SOLID DRAWING2 and Thread Milling, all chamfers), `pe_fillet_pick_refused` (Add an edge, OK: refused, the solid unchanged).

### 10.4 Pick, chain, direction and type changes (SPE-3 item 1; core_ui cui_pedit.c pe_patch / pe_fl_patch2, cui_fillet.c pe_fl_picks)
- Fillet / Chamfer: Add / Reselect on the body before the op (the replay, 10.3). The new McSldEntOp lists are written as sld_fillet stores
  picks: per picked face (list A) / edge (list B) the record naming it - its mcEptrPtr; here the stored record whose name equals the replayed
  entity's (sld_names_id; a name shared by several entities is refused, Parasolid's order NOT DECODED, SS-5) - and its box centre
  (ps_get_bbox_center, FUN_180275980 = sld_names_center); a body pick sets op+0x90 with empty lists; a chamfer's per-edge side byte = Switch All
  Reference Faces (as cui_sldsave.c writes a new chamfer). The op is written with sld_op_write and spliced into the block (pe_splice_op); the
  history then replays through 10.2's rewrite (the op's own lists n1 / n2 change).
- Extrude: Rechain / a chain's direction / Cut <-> Boss. The op written as sld_extrude writes one (cui_sldsave.c build_op): per chain the
  entities' eptrs and reversed flags, op+0xa0 = the first entity's flag, op+0xc0 / +0xa8 as stored for a chain stored as it is (0 otherwise, as a
  new op), SLD_EXT_CHAIN_DATA = the direction then the Top plane; P's vector = the first chain's direction; op type Cut 0 / Boss 1 (factory
  FUN_180267440). Create <-> Cut / Boss stays refused: in edit mode the Create button is greyed (extrude.md 1.7). A stored chain whose data is
  not the Top plane is refused (this kernel extrudes along Z).
Tests: solid `pe_fillet_pick_add` (a second edge added to a stored fillet: list B 2 entries, saved, reopened), `pe_cube_type_boss` (test-cube's
Cut -> Boss, saved, reopened), `pe_cube_reverse_chain` (op 0's chain reversed: the cube goes to z 0..6, chain data / vector +Z, saved,
reopened). Rechain (new chains) runs the same op writer; no scene picks new chains yet.

### 10.5 Variable and Face to Face Fillet edits (SPE-3 item 2; core_ui cui_fillet.c fl_edit_part / pe_fill, cui_pedit.c pe_fl_apply_cb)
As fl_edit loads them for an op made in the session (formats/solid_fillet.md 12 / 13): a Variable Fillet (SldFilletOp with SLD_FILLET_PARAMS
P+0 = FlowType + 1) gets the panel's FlowType and, per list-B edge, its radius points from the op's items (FUN_1801c77e0: item+0x08 params,
+0x30 radii; i32 k each, FUN_180281880); a Face to Face Fillet (SldFxfOp) gets type / hold / radius / width / ratio / propagate / curvature
from its P (0x28 bytes), the help point (op+0x11c / +0x120), selection 1 = the first op+0x118 entries of list A, selection 2 = the rest (kept in
fl_pk[0] as faces), the hold lines = list B. OK / preview write the panel back into the stored op (pe_fill: P, the items per list-B edge in the
list's order, the help point; with changed picks the lists as 10.4, Face to Face list A = selection 1 then 2 and op+0x118 = selection 1's count),
the op is written with sld_op_write and spliced; an op that comes out byte for byte as stored is not rebuilt (FUN_1801290f0's "unchanged").
The variable fillet's Dynamic radius placement stays refused as in the session command (NOT DECODED). Tests: solid `pe_varfillet` (a variable
fillet written here, reopened, Set All: the radius points 2 / 4 / 2 -> 4 / 4 / 4, saved, reopened), `pe_fxfillet` (a face-face fillet written
here, reopened, radius 2 -> 3, saved, reopened). No Mastercam-written part here has a replayable Variable / Face to Face fillet.

### 10.6 An edit that removes a face a toolpath picked (SPE-3 item 3; viewer/sld_names.cpp sld_names_rewrite, cui_pedit.c)
Decoded (decomp/sld_regen/extrude_regen.c, regen_rename.c, entop_write.c, entop_write2.c, pick_redirect.c):
- An op's regenerate keeps the records it had: SldExtrudeOp's (FUN_18027c0c0 -> sld_extrude) lists are stored by FUN_1802656b0 (n1) /
  FUN_1802655b0 (n2), which move the current list to the previous one (op+0x44 / +0x48 -> +0x50 / +0x58, op+0x60 / +0x68 -> +0x70 / +0x78)
  without freeing it (the block of two regens ago is freed, or reused when its count is the new one's). So the stored records stay alive and
  FUN_1802645c0 links them to the new ones (+0x20) or flags them gone (+0x28 |= 2).
- Before each active op regenerates the replay calls its vfunc 1 with mode 2 (FUN_18026b6b0); for a McSldEntOp that is FUN_180275f30 ->
  FUN_18026a010 on every pick: a gone record -> NULL, a record of the replay's own list (+0x28 bit 0) as it is, any other -> its +0x20 link
  (the new record). Mode 1 (FUN_180269d90) is the plain +0x20 link; mode 0 the load's id -> pointer (FUN_18026a240).
- The SldToolPOp's regenerate (FUN_18028f030) resolves its picks (FUN_180269310: the pointed-to record's +0x18 tag); an entry that does not
  resolve (the NULL) sets op+0xa, and at the end message_box_ok(0x133 = sld 307 "Toolpath input edge(s)/face(s) not found.", caption 0xc9 =
  201) and a u16 write of 1 at op+9 - op+9 (dirty) = 1, op+0xa = 0.
- Its writer (FUN_1802907e0 -> McSldEntOp FUN_180276400) writes the picks as their 8-byte pointer values: a NULL pick is written as id 0
  (on the next open: no record, no face, sldtoolp.c rec_op -1); a redirected pick is the new record's address = its id (FUN_18026c690).
Ported: the rewrite (10.2) sets, in each toolpath op (kept raw), every face / edge id naming a gone record to 0 and op+9 / +0xa to 1 / 0;
the OK shows sld 307 (caption 201) once; matched picks keep their stored ids, which the rewrite gave the new records. The toolpaths are
dirtied as 10.1. Refused (NOT PORTED): a chain toolpath (kinds 1 / 2, the op+0xd0 list) losing an edge / face.
Open: what a toolpath op regenerates with a face list entry 0 is the engine's - ours (cam3d) regenerates as with no picked face (the
pe_toolpath_face_gone scene's Raster: 1879 moves); Mastercam's behaviour for it is NOT DECODED.
Test: op_scenes.txt `pe_toolpath_face_gone` (test-cube: Cut -> 3 mm, saved; a Raster on its floor face, saved, reopened, regenerated; the
Cut back to Through all: sld 307, op 5 dirty, saved: the toolpath op's face id 0, op+9 / +0xa = 1 / 0; reopened).

### 10.7 Revolve edits, Extrude Both / Draft edits, the other op kinds (SPE-3 item 4, 2026-11-30; branch sld-part-edit4; core_ui cui_pedit.c)
Mastercam: mc_op_modifyOpParams on a SldRevolveOp is the Revolve command on the op in modify mode, as for an Extrude (10); the panel is
`SolidsRevolveManagerView`. Its modify-mode bindings (BAML, `tools/baml_dump.py` on mcgeomsld.ui `solids/revolve/solidsrevolvemanagerview.baml`):
FunctionPanel OK-Regen instead of OK-New (`HasOKNewButton = !ModifyParams`, `HasOKRegenButton = ModifyParams`), "_Create body" radio and
"Create a single _operation" `IsEnabled = !ModifyParams` (BooleanNegationConverter), Cut / Boss `IsEnabled = EnableCutBoss`, the target button
`EnableSelectTargetBody` - the same bindings as the Extrude view's (extrude.md 1.7). The Revolve view has no AutoOpType checkbox (nor have the
Sweep / Loft views). How the Revolve app's view model computes EnableCutBoss / EnableSelectTargetBody is NOT DECODED (ours: the Extrude rules,
cui_extrude.c ex_enables, as for a session revolve).
Ported (stored Revolve / Revolve Cut / Revolve Boss, op types 5 / 3 / 4):
- Edit Parameters / the double-click open the Revolve panel in edit mode (pe_feat): the type from the op type, the axis from SLD_REVOLVE_PARAMS
  +0x10 (the line's eptr) / +0x18 (the pick parameter) by FUN_180111cb0's rule (from the end nearest the pick, >= 0.5 = the second end; sld_revolve
  0x1800e8fc0 passes both to it, ~/mastercam-re/work/occt/plan/sld_core.c l.1283), start / end angle +0x20 / +0x28 radians -> degrees, the chains
  from the McChainOp.
- OK / preview (pe_rv_patch): +0x20 / +0x28 = the panel's angles in radians; Cut <-> Boss = op type 3 <-> 4 (op header and the McOperation base's
  type) and P+0 = 1 <-> 2 (measured: P+0 = 0 / 1 in every corpus op 5 / 3); the op written again with sld_op_write (the same writer as 10.2's
  rewrite) and spliced; then 10's replay / 10.2's rewrite (a partial turn adds the start cap 0x35 and the end names of surface_selection.md
  7.11), undo, toolpaths (10.1), save, project as 10. OK with unchanged values does not rebuild (ex_unchanged compares the axis and angles).
- Panel (Qt expanel.cpp): AutoOpType hidden in the Revolve / Sweep / Loft panels (BAML above). Create body / single operation greyed and
  "Regen" were already ex_enables' (edit mode), now also on a part solid's revolve.
Refused (NOT DECODED / NOT PORTED; the edit stays open with the reason):
- Create <-> Cut / Boss (the Create body radio is greyed in modify mode, BAML);
- a new axis (Select Axis) or Reverse Axis: how the Revolve app writes the panel's axis into +0x10 / +0x18, and whether Reverse Axis changes the
  pick parameter or sets a +0x30 flag, are NOT DECODED (the app's panel <-> P mapping, occt_3d_plan.md S6 "To decode") - **decoded and ported since 10.11** (SPE-5);
- new chains / a reversed chain: the revolve's McChainOp chain data is NOT DECODED;
- the reverse / thin bytes +0x30..+0x3f (which is which NOT DECODED, 7.11; the replay refuses them - set in no corpus op) - since 10.11: +0x30 reverse (replayed), +0x38 thin wall (refused);
- (ours, a guard in pe_regen) a replayed body whose written XT does not read back here (xt_occt): occt_xt writes some replayed revolves with an edge
  curve off its face's surface by more than the edge tolerance - CAMSHAFT 5.4e-4, WORM GEAR 1.5e-4, CUSTOM APPLICATION PORT EXPERT 1.1e-4 (all even
  at the stored 0 .. 360) - and cannot write the FLOW TOOL AXIS CONTROL SURFACE revolve cuts' lemon tori; such an edit would save a part that does
  not reopen. Replayed revolves whose XT round-trips: TUTORIAL #4 PINCH TURN, IMPELLER WITH TILTED CURVE. **Since 10.8 (SPE-4) also CAMSHAFT, WORM
  GEAR, CUSTOM APPLICATION PORT EXPERT and FLOW TOOL AXIS CONTROL SURFACE** - the guard stays (it refuses only an XT that does not read back).
Extrude Both directions / Draft (item 2): nothing was refused by the edit itself - an Extrude edit patches P and replays; since sld-names2 (7.12)
these ops replay, so their edits run. Still refused through the replay: Both + Draft and Thin wall (their names are NOT DECODED, 7.12). No
corpus solid with a Both-directions op replays (its later ops: boolean splits / spline chains / other op kinds), so the Both edit is tested on a
part written here.
The other op kinds (item 3): the replay (sld_names.cpp) covers Extrude / Cut / Boss, Revolve, the blends (10.3 / 10.5) and SldBodyOp; editing a
SldBodyOp (a brick: its own XT copy): nothing to edit, as in Mastercam (decoded 2026-12-17, 10.12). Shell, Thicken, Draft faces, the primitives: 10.12;
Boolean: 10.13; Pattern: 10.14. Sweep, Loft, Trim stay refused (no replay; pe_can_edit's message).
Tests (solid_scenes.txt): `pe_rev_pinch` (TUTORIAL #4 PINCH TURN.mcam: Revolve 0 .. 360 -> 0 .. 180, undo / redo, saved, reopened: replays with its
own names), `pe_rev_project` (start 90, project round trip, saved), `pe_rev_refused` (Reverse Axis, Create -> Cut, a reversed chain: refused),
`pe_rev_boss_xt` (FLOW TOOL AXIS CONTROL SURFACE solid 4: Revolve Cut -> Boss: the written op is read back as a Boss and replays, then
the edit is refused by the XT writer's lemon torus - no corpus Revolve Cut / Boss here has an XT that round-trips, so Cut <-> Boss is not shown
saved; since 10.8 it is saved and reopened), `pe_rev_xt_refused` (CAMSHAFT 0 .. 180: the read-back guard; since 10.8 `pe_rev_camshaft`, saved
and reopened), `pe_draft_angle` (EXTRUDE.mcam, a Mastercam Draft extrude: 5 -> 10 degrees,
Reverse, saved, reopened), `pe_both_dist` (a Both-directions extrude written here: 10 -> 15, saved, reopened; Draft / Thin wall on it refused).

### 10.8 The XT writer on replayed revolves (SPE-4, 2026-11-30; branch sld-save; occt_solid.cpp revol_*, occt/occt_xt.cpp)
Cause (measured): CAMSHAFT's stored XT has 5 CONE + 2 CYLINDER faces, the replay had 2 CONE + 5 CYLINDER. OpenCASCADE's BRepSweep_Rotation takes a
profile line that is nearly parallel (or perpendicular) to the axis for an exact cylinder (plane) and widens the edge tolerances to cover the gap
(scratch test: a line 2 long whose ends differ by 5.5e-4 in radius -> Geom_CylindricalSurface, edge tolerance 8.2e-4; 1e-3 -> a cone). Parasolid's
spin keeps the cone: the corpus XT holds CONE faces with sin_half_angle 2.6e-7 .. 4.6e-4 (CAMSHAFT), 9.6e-6 .. 2.8e-4 (WORM GEAR sld_163). The writer
writes every edge accurate (formats/occt_xt.md 2), so the circles at the cylinder's ends were written up to 5.4e-4 in off their surface and our
reader (xt_occt) refused the part. Fixed:
- Kernel (ours): after the revolve, a profile line whose face OpenCASCADE made a cylinder / plane although its ends differ by more than Parasolid's
  linear resolution (BODY.res_linear 1e-8 m) is revolved again as a degree-1 B-spline with arc-length parameter (Geom_SurfaceOfRevolution, exact),
  and that face's surface is replaced by the exact cone with the same parametrisation (u the turn, v the line's arc length; the pcurves shifted by
  the reference point's v only). CAMSHAFT's written XT now has the stored geometry: 5 CONE (same half angles) + 2 CYLINDER.
- Writer, tori (ref p.58: "Apple - the outer part of a self-intersecting torus (a <= b, a > 0), Lemon - the inner part (a < 0, |a| < b)"): an OCCT
  torus with major <= minor is written as Parasolid's apple (major R) when the face lies where R + r cos v >= 0, else as the lemon (major -R; the
  same point set at (u + pi, pi - v)); a face on both parts is refused. Mastercam writes lemons (WORM GEAR sld_163: major -2.1268 / minor 2.1649 and
  -0.8481 / 0.8861). Our reader already read them (xtfix2).
- Writer, closed curves (ref p.35: "closed non-periodic curves are not able to be attached to topology"): an edge's closed non-periodic B-spline
  (OpenCASCADE's closed intersection curves, e.g. FLOW TOOL AXIS CONTROL SURFACE's cylinder / cylinder loops - Parasolid has INTERSECTION curves
  there) is written in periodic form when Geom_BSplineCurve::SetPeriodic stays within 1e-8 m of it, else refused (INTERSECTION curves are NOT
  PORTED in the writer).
- Reader (ours): ShapeFix_Face::FixMissingSeam throwing ("Bnd_Box is void", a cylinder bounded by two periodic B-curve rings) is caught; the face
  stays without the seam as when the fix fails (the body reads back valid, same volume).
Verified (replay -> occt_xt -> xt_occt, scratch harness): every replayable revolve solid of the 2017 corpus parts round-trips - TUTORIAL #4 PINCH
TURN, CAMSHAFT, IMPELLER WITH TILTED CURVE sld_9, WORM GEAR sld_163, CUSTOM APPLICATION PORT EXPERT sld_17 .. 25 / 38, FLOW TOOL AXIS CONTROL
SURFACE sld_7 .. 15: valid, volume equal to 2.5e-7 relative (the lemon solids sld_8 .. 11 to 2.1e-6: the reader builds a lemon as a surface of revolution).
The read-back guard of 10.7 stays as a safety net. Scenes: `pe_rev_camshaft` (was pe_rev_xt_refused: CAMSHAFT 0 .. 180 saved and reopened),
`pe_rev_boss_xt` (FLOW TOOL AXIS CONTROL SURFACE Revolve Cut -> Boss, now saved and reopened).
Suites: sld_names_test 654 / 889 replayed as before, XT-matched faces 10461 -> 10484 (the revolve faces now cones as stored: CAMSHAFT 11 -> 14,
WORM GEAR sld_163 25 -> 31, CUSTOM APPLICATION PORT EXPERT sld_38 15 -> 16; re-blessed); xt_roundtrip (corpus XT read -> written -> read): only
WRITE_FAIL -> OK (IMPELLER WITH TILTED CURVE sld_9 x3) or WRITE_FAIL -> MISMATCH (the FLOW TOOL lemon solids, CONNECTING ROD sld_5: written now, the
re-read volume off by more than the harness' 1e-9 - their INTERSECTION curves come back as fitted B-curves); summary re-blessed.
NOT DECODED / NOT PORTED: writing INTERSECTION curves (the writer's B-curves are OCCT's fits); which OCCT tolerance rule Parasolid's spin replaces
(ours: the 1e-8 m test); a revolved arc whose centre is off the axis by a tolerance (not seen).

### 10.9 Revolves made here saved with their history (SPE-6, 2026-11-30; core_ui cui_sldsave.c build_op, mcam_saveops.c)
Mastercam: sld_revolve (0x1800e8fc0, ~/mastercam-re/work/occt/plan/sld_core.c l.1360-1375) makes the op as sld_extrude: FUN_1802881d0 (ctor),
FUN_1802654e0 (op id), FUN_180289450 (SLD_REVOLVE_PARAMS from the app), FUN_180265610 (name), vfunc 0x1c8 (the group's chains), FUN_1802656b0 (n1).
Written by FUN_1802895b0: McChainOp (no chain data) + 0x58 bytes (sld_ops.c). Layout measured on the 185 corpus revolve ops (scratch census over
sld_op_read): 1 chain each; op+0xa0 = the chain's first entity's reversed flag (185 / 185); op+0xc0 / +0xa8 0; +0x90 0; +0x40 / +0x41 = 0 / 12;
P+0 type 0 Create / 1 Cut (op 5 / 3; no Boss op in the corpus, ours 2 as the Extrude's); P+4..7 0; P+8 target: Create 0 (77; 0x7fffffff in 7), Cut
= the solid itself (101 / 101); +0x10 the axis line's eptr (a line 185 / 185); +0x18 the pick parameter; +0x20 / +0x28 start / end angle in
radians; +0x30..+0x3f 0; +0x40 / +0x48 = 0.1 / 0.1 (185 / 185: the thin-wall thicknesses); +0x50..+0x57 0. Names: the kernel's (7.11).
Ported: the Revolve feature keeps the line its axis was picked on (ExtrudeParams.raxl = entity + 1, raxt = the pick point's parameter on the line,
0 .. 1; FUN_180111cb0's side of 0.5 = the nearest end, as ex_axis_from_line; project line `XREV ... line t`); the save writes the SldRevolveOp
above (name = the feature's, else opmanres "Revolve" / "Revolve Cut" / "Revolve Boss"), the axis token and a Cut / Boss target resolved by
mcam_saveops.c. Reopened, the op is the stored revolve of 10.7 (editable, replays with its names).
Refused (the solid is saved as a brick, as before; the message names it): an axis from two points or after Reverse Axis - how the Revolve app
stores them in +0x10 / +0x18 / +0x30 is NOT DECODED (SPE-5). Thin revolve is not ported. Since 10.11: after Reverse Axis saved with the history; two points removed (SPE-8)
(Mastercam's axis is always a line).
Tests (solid_scenes.txt): `rv_save` (a rectangle about a line: saved with its history, reopened, 0 .. 360 -> 0 .. 180 edited, saved, reopened),
`rv_cut_save` (a Revolve Cut of a block, saved, reopened, Cut -> Boss, saved, reopened), `rv_axis_points` (two-point axis: a brick, the reason; dropped with the two-point mode, SPE-8);
the written ops compared with the corpus' (same field values as above; sld_names_test replays them strictly).

### 10.10 Solids > Boolean with the decoded tool names (SLD-N5, 2026-11-30; core_ui cui_fillet.c, cui_sldsave.c, mcam_saveops.c)
The command's result and names now come from the replay's kernel ocs_boolean_replay (formats/surface_selection.md 7.15: one boolean with all the
tools, ps_handle_imprinted_entities' 0x3d / 0x3e - ref1 the tool solid's own record, ref2 the tool solid - and 0x43 / 0x44 for split pieces, no
n2); ocs_boolean still runs first for the command's checks and message ids, and when the decoded boolean fails where it did not, its result is
kept with the op unnamed (a brick save). The save writes ref1 = the id the tool solid's own save gives that record and ref2 = the tool solid's
eptr (SLD_TOOL_TOKEN resolved by mcam_saveops.c). Record ids are save-time addresses in Mastercam (3.2.1), unique in the file; ours were unique
per solid only, so a tool body's ids are now offset by (its index + 1) << 32 (ours; the other solids keep their ids).
Checked: sx_bool_save / bl_save_reopen (two extrudes, Boolean Add): the op's n1 kinds 0x2d x 4, 0x3d x 11, 0x18 x 5, 0x33 x 2, 0x3e x 5 - the
kinds of the corpus census (7.15), every 0x3d / 0x3e ref1 a record id of the tool solid's op, ref2 = its eptr, n2 empty; reopened, both solids
replay strictly with their names (sld_names_test). Replaces solid_boolean_save.md 2's ASSUMED 0x34 / 0x18.


### 10.11 Revolve axis, Reverse Axis and the flag bytes decoded (SPE-5, 2026-11-30; branch sld-rev-axis; formats/solid_revolve.md "Axis, Reverse Axis, flags")
Decoded from the C++/CLI bridge (mcgeomsld.interop.dll, ilspycmd: SolidsRevolveManagerViewModel -> native model slots) and mcgeomsld.dll
(SolidsRevolveApp / SolidsRevolveManagerDialog; decomp/revolve/):
- +0x10 / +0x18 are the dialog's axis line and pick parameter (GetParams FUN_1801388b0 from dialog +0x16c0 / +0x16c8). Select Axis (FUN_180151660)
  picks a **line only** (get_event type mask 2, prompt sld 456): a Mastercam 2017 revolve has no two-point axis (sld 917 is unused code-wise).
- Reverse Axis (FUN_180151030) = `+0x18 = (+0x18 <= 0.5) ? 1.0 : 0.0` (no flag). Corpus: one op holds exactly 0.0 (Drill 5 axis.mcam sld_19,
  0 .. 180) - the trace of a Reverse Axis; the other 184 hold pick values 0.029 .. 0.894.
- +0x30 = the reverse byte FUN_180039730 reads (sweep start - end, start rotation negated); no app code writes it (only C-Hook callers can).
  +0x38 = Thin Wall (byte), +0x3c its direction (int), +0x40 / +0x48 Direction 1 / 2; +0x31..+0x37 / +0x39..+0x3b padding. Defaults: the image
  0x1803b96b0 (end 2 pi, thicknesses 0.1, the rest 0). Corpus: +0x30..+0x3f and +0x50..+0x57 zero in 185 / 185; +0x40 / +0x48 0.1 in 185 / 185
  (also in the 5 metric parts).
Ported: Reverse Axis / Select Axis (a line) in Revolve edits of part solids (pe_rv_patch writes +0x10 / +0x18, then 10.7's replay / save); a
revolve made here after Reverse Axis is saved with its history; the replay takes +0x30 (angles negated - verified on the corpus by a scratch
harness: every replayable revolve op with +0x30 = 1 and its angles negated replays to the stored names and volume) and refuses +0x38 (thin wall,
NOT PORTED). Still refused: a line made after a part was opened as a part solid's new
axis (ours: no eptr before save).
Scenes (solid_scenes.txt): `rv_revaxis_save` (a revolve made here, Reverse Axis, saved with history: +0x18 0.0, reopened, Reverse Axis again: 1.0,
saved, reopened), `pe_rev_pinch_revaxis` (TUTORIAL #4 PINCH TURN: 0 .. 180, then Reverse Axis: the half turn on the other side, saved,
reopened), `pe_rev_selaxis` (a second line picked as the axis of a part solid's revolve: +0x10 the new line, undo / redo, saved, reopened),
`pe_rev_axis_refused` (a line drawn after opening: refused with the reason); `pe_rev_refused` no longer contains Reverse Axis.
SPE-8 (user, 2026-11-30): the two-point axis mode is removed - the Revolve axis is a line only, as FUN_180151660; `rv_axis_points` dropped. The
thin-wall thicknesses are written 0.1 / 0.1 in both units, from the stored data.

### 10.12 A stored Body op, and Shell / Draft / Thicken / primitive edits (2026-12-17, branch solid-edit; core_ui cui_pedit.c, cui_fillet.c, cui_sldpnl.c, cui_geo.c, cui_surf.c, cui_extrude.c)
**SldBodyOp (0xe): Mastercam has nothing to edit** (decoded from mcgeomsld.dll). vtable 0x180309c90: slot 27 (modify parameters) = FUN_1802649a0,
`xor al, al; ret`; slot 29 (can modify parameters) = FUN_180262e50, returns 0; slot 30 returns 0. mc_op_modifyOpParams 0x18002cdf0 ->
FUN_18026a9c0 does nothing more with that result: no panel, no message. The Solids manager (mastercam.dll):
- the double-click (FUN_18022d2b0 -> FUN_18022d320) asks only mc_op_isEditable, so it runs the stub: nothing happens, silently;
- the right-click menu (FUN_180230a10) adds "Edit Parameters" only when mc_op_canModifyParams (0x18002be40 -> slot 29) is true and exactly one
  row is selected; greyed when not mc_op_isEditable. So a Body op has no such item.
The same stub answers 0 for the Toolpath op 0x18, the FBM Drill op 0x1b and the Lathe Toolpath op 0x1c; every other op type returns 1.
Port: sm_pop_can_modify (cui_extrude.c), used by sm_menu and sm_dblclk.

**Slot 27 of the others** (every one stores the panel's name afterwards, FUN_180265610 + HistDlg_setOpName):
- SldShellOp FUN_180289d20: SolidShellWithUI(bodies, faces, P = op+0xf0, name); then list A from the faces, op+0x90 = a body was picked.
- SldDraftFaceOp FUN_180279eb0: SolidDraftWithUI(.., P = op+0xf0); type 0 (to face): list A's last entry is the reference face.
- SldThickenOp FUN_18028c1f0: SolidThickenWithUI 0x18016ae20 (P loaded by FUN_18016e0c0, stored by FUN_18016d140).
- SldPrimitiveOp FUN_1802878a0: sld_modify_primitive(P = op+0x90).
Port: the panels these ops already had, opened on the op (fl_edit_part, mpp_thk_edit, geo_prim_edit_op), OK through pe_fl_apply_cb: the op read,
filled, written, the history replayed, the XT read back, one undo step. An OK that leaves the op byte for byte as stored rebuilds nothing. A
primitive's number given back within 1e-12 of the stored one keeps its stored bytes (ours). Refused as before: Draft to Extrude (type 3), a
history that does not replay to the stored names, an XT that does not read back.

### 10.13 A stored Boolean op, and several Booleans in one history (2026-12-17, branch solid-edit; viewer/sld_names.cpp, occt_solid.cpp, cui_fillet.c, cui_pedit.c)
SldBooleanOp slot 27 FUN_180276e70: the op type 0xb / 0xc / 0xd -> the panel's Remove / Common / Add; each tool solid made again from its own
history (mc_recreate_tool; a failure marks the op invalid, op+10 = 1); SolidBooleanWithUI(bodies, type, .., name). Port: fl_edit_part with the
target before the op (body 0) and the replayed tools (bodies 1 ..); the type, the name and the tool list are written.
**The tool list** (the panel's Add Selection / Reselect All and the list's Remove; Select Target Body is greyed, BAML IsEnabled = !ModifyParams): the app's OK in modify
mode, FUN_1801a1ed0, makes every listed body a tool (sld_solid_is_tool 0x1800ccef0: SOLID_ID +0x70 |= 4), stores the list (FUN_1802776a0: op+0x90 count, +0x98 eptrs) and
gives the bodies taken off it back (sld_solid_is_not_tool 0x1800ccdd0: the bit cleared, the solid listed at the top level again); slot 27 itself ignores the list it gets back.
Port: pe_tools_apply, in the same undo step. A body taken off the list gets its own XT again (Mastercam's parts keep a tool's history only). Can be added: any solid of the part
with a history that is not a tool, and not one that itself uses the target (ours: a circle). Ours: the parts saved here give the records of every ordinary body the
same ids (cui_sldsave.c body_base; Mastercam's are addresses), so an added body whose ids clash gets them shifted (sld_opsblock_shift). Saved: the flag bit (Solid.toolchg);
project line SOLIDTOOL. Not ported: "Non-associative" on a stored op; the preview does not hide an added body. Test `pe2_tools`.
**The name**: slot 27 takes it from FUN_180263c40: the stored one (op+0x20), or when that is empty the type's name (GetOpInfoFromOpType), which it stores in the op at once
(FUN_180265610). Every slot 27 does, so no panel ever opens with a blank name; "Name cannot be blank" (sld 2001, validator FUN_180216e00) only tests the box. After the dialog the
panel's name is stored always. Port: pe_opname; the type's name is stored with the OK (ours: Mastercam keeps it in memory after a Cancel too). An edit that changes names only
replays nothing (hedit 2, the SOLID_ID box as stored). Tests `pe2_noname`, `pe2_rename`.
Several Booleans in one history replay now: the copies of the tool solids' records are numbered through the whole history (ocs_boolean_replay's
tbase; before, 7.15 refused a second one). When an edit renames records, a 0x3d / 0x3e / 0x43 / 0x44 record's ref1 is the id in the tool solid's own
stored list (SldNames::rec_ids).
**An op of a tool solid** (listed in the tree under the op that uses it: mc_add_solid_to_dialog 0x18002af00 leaves tools out at the top level, op slot 38 gives them - Boolean
FUN_180276e10; a Pattern of ops none, FUN_180283f40). FUN_18026a9c0: the op is dirty (+9 = 1), FUN_18026c590 asks slot 5 of every op of the other histories whether it uses the
dirty solid (Boolean FUN_1802770f0, Pattern FUN_180284460) and marks those dirty; OK-Regen (FUN_18026a640) goes up to the outermost solid that is no tool and regenerates it, the
Boolean's regen FUN_180277340 making each tool again (mc_recreate_tool -> FUN_18026bb40). Port: the tool's history is edited, then every solid above it is rebuilt from its own
history (pe_chain_up), one undo step. Ours: when one of those does not rebuild, nothing is changed and the reason is shown (Mastercam leaves the op marked invalid). Refused: a
solid that is the copy a Pattern keeps of an operation (edit the operation). Tests `pe2_tool`, `pe2_tool_fail`. No sample has a tool inside a tool: more than one level is untested.
A guard (ours): the strict replay compares names, which carry no
sizes; for a history with a Boolean or a Sweep the replayed volume (1e-5) and box (1e-4 of its size) must be the stored body's too (pe_bool_geom), so a part
already saved in that state is refused instead of being rebuilt with another shape.
An op that a later Pattern repeats: 10.14.

### 10.14 Spline chains, a stored Pattern, and the ops it repeats (2026-12-17, branch solid-edit; viewer/occt_solid.cpp, occt_solid_ent.h, sld_names.cpp, cui_pedit.c, cui_fillet.c)
**A spline in an Extrude's chain** (FUN_180038be0, one sheet per chain): ps_chain_to_ps_curves gives one curve per entity; a NURBS curve (class 0x80)
goes through ps_nurb_to_ps_nurb 0x18004d020 (degree +0xd0, doubles per pole +0xd1, knots at +0xd8, then the poles; trimmed to +0x98 / +0xa0). The
imprinted edges of an entity of class 8 / 0x80 are named 2 instead of 1 (ref1 = the entity, ref2 = the number of the edge), the swept edge 5 instead of
4, the side face 0x20 instead of 0x1f (ps_sweep_sheet, decomp/solid_history/h10_sweep_naming.c). A **closed** curve is two edges: cut at the middle of
its range (measured, the stored XT of both main solids of TUTORIAL #1 TURNING: range 0 .. 4, side edges at 0 and 2); stored names 2 (entity, 0) and
2 (entity, 1), both swept edges and faces (entity, 0). [inferred] number 0 = the first half. Port: OcsSeg type 3. Checked: op 11 of both main solids, and op 1 of
"Solids_6 EXERCISE" sld_39 (13 lines / arcs + 2 open curves) give the stored names. Refused: a parametric spline (class 8; none in an Extrude of the
samples), a spline chain with Draft or Thin wall (PROJECTLETTERS op 2).
**An extrude direction that is not the chain plane's normal** (the same op 1: 5 degrees off): the profile lies in the chain's own plane, swept along the vector.
**Seams**: a new edge that runs along OpenCASCADE's seam of a revolved face (a pocket wall through the axis: op 12) is a real edge (on_seam: a seam has
only one face). Volumes: face by face (volume_of).
So all 18 ops of both main solids of both TUTORIAL #1 TURNING parts (X9 and 2017) replay to exactly the stored names (88 faces); the four Booleans with
B-spline tool bodies take about 5 s each, on all cores.
**SldPatternOp, slot 27 FUN_180283f70**: SolidPatternWithUI(P = op+0xf0, name, the patterned ops op+0x198, the removed instances op+0x1a8, the manual
transforms op+0x1b8), then the lists and the name stored. Port: the Circular Pattern panel on the op; instances, centre, angle, full circle, limit, reverse and
the name are written. **Which ops it repeats cannot be changed** in Mastercam either: Add Selection / Reselect All are greyed in modify mode (solidscircularpatternmanagerview.baml,
IsEnabled = !ModifyParams), the app's OK does nothing then (FUN_1801b15c0 at 0x1801b1878 skips to 0x1801b1a5e), slot 27 writes back only P, the removed instances, the manual
transforms and the name, and FUN_180284dc0 (op+0x198) is called for a new op only. Greyed here too. Not ported: the removed instances; Rectangular / Manual patterns and patterns of bodies (no replay).
**An op a Pattern repeats**: Mastercam makes the Pattern's tool solids again at each regen (FUN_1800e4ad0; FUN_1800e5470: the op's chains and parameters
with P+0 = 0 Create) and deletes the old ones. Measured on the 6 parts: a stored tool solid (no XT) holds one SldExtrudeOp = the patterned op with type 2,
id 0, P+0 = 0, the same name, chains and the other P bytes; its records carry the patterned op's id. Port (ours in keeping the solid): the tool solid keeps its eptr and
record ids and gets the new parameters and name, in the same undo step (pe_pat_sync); saved as its history without an XT, as it was. Refused: other chains, and
options that change the number or kinds of the tool's records.
Saving such an edit: the Booleans' edges off one of their faces are written as tolerant edges (occt_xt.md 14); reading the stored body: xt_occt_fixes.md 8.13.
Tests (solid_scenes.txt, TUTORIAL #1 TURNING): `pe2_pattern` (op 3: 4 -> 2 instances, the name; the list stays as it is), `pe2_pat_feat` (op 2, which op 3 repeats: depth 0.25
-> 0.2, the tool solid too), `pe2_spline` (op 11); each: OK unchanged, Cancel, changed, the part saved and reopened; pe2_pat_feat also undo / redo and the project.

### 10.15 A stored Sweep (2026-12-17, branch solid-edit; viewer/occt_solid.cpp sweep_tool, sld_names.cpp replay_sweep, cui_pedit.c pe_sw_patch)
Geometry and names: solid_sweep.md "Names and replay". Port: the Solid Sweep panel on the op (type, the sections, the path op+0xe8 with the first entity's direction op+0xf4). Written: the
name, Cut <-> Boss, another path. Refused: other sections (their chain data is NOT DECODED), a path with a spline (FUN_1800f9680 makes it from sections and B-surfaces, not ported).
The names do not say which way the path runs: volume and box are compared too (10.13). Test `pe2_sweep` (Multiaxis Essentials TUTORIAL 3). Loft: not replayed (solid_sweep.md).

## 11. A copied operation's SldToolPOp (2026-12-17)
list_op_copy (mccore 0x1800b8700; also InitOperation's previous op) calls `sld_copy_toolp(solid, link, &new)` (mcgeomsld 0x1800b2680) for every TP record
of kind 4 or 7 that names a solid, and writes the new link into the copy's record; when it fails the link stays the source's.
sld_copy_toolp: FUN_18026a5c0 finds the op of that link, `FUN_180268570(opsfile, op, &new, 0, 0, 0)`: a new op of the same class, all fields copied
(FUN_180262b90 case 0x18 = FUN_1802628a0, then slot 39 FUN_18028c950: own copies of the lists), link = FUN_18026a080 (the highest + 1), inserted at the
source's op id + 1; the history position +1 when it was at or behind that place; every later op gets its new index as op id (FUN_1802654e0: +0x34 and
the op id in each of its four lists' entity records). Ported in mcam_saveops.c (sld_copy_link / sld_put_copies; a brick of the session: the SldNew
branch). A later op with entity records of its own: not renumbered here, the copy keeps the source's link.
