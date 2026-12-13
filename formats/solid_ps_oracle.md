# The Parasolid oracle (pskernel.dll) - Chamfer and Shell checked against the real kernel (2026-11-25)

LOCAL ONLY: `pskernel.dll` is Siemens' and is never committed; the harness code (`tools/peloader/ps_oracle.c`, `tools/tests/sld_ps_compare.cpp`,
`tools/tests/ps_oracle_chamfer.sh`) is ours and contains no kernel material. The DLL is read from `~/mastercam-re/work/bin_raw/pskernel.dll` (2017 media).

## 1. Running the kernel
`tools/peloader/peloader pskernel.dll --ps CASES [--out RESULTS]`. The kernel imports only MSVCR120 (71) + KERNEL32 (30); the peloader answers them (win32.c: TLS,
events, GetModuleHandleA, DisableThreadLibraryCalls, GetProcessTimes; msvcr_more.c; ps_oracle.c: `_setjmp` / `longjmp` (register save, no unwinding), `_dclass`).
- `PK_SESSION_register_frustrum`: the kernel needs a frustrum. Slots used: 0 FSTART, 1 FABORT, 2 FSTOP (each `(int *ifail)`: set 0), 3 FMALLO, 4 FMFREE
  (`(int *nbytes, char **mem, int *ifail)`; calloc / free). All other slots point at a function that logs. mcgeomsld.dll only replaces slot 5 (a graphics slot) around
  drawing; the base frustrum is not in any 2017 binary we have (nothing imports `PK_SESSION_start`), so ours is minimal.
- `PK_SESSION_start(options)`: options `{u32 version}`; version 0 -> 5022 (bad option), **1 -> ok**.
- Then the PK API works: `PK_BODY_create_solid_block(x, y, z, basis{loc, axis, ref}, &body)` makes a block centred in x / y with its base on z = 0;
  `PK_BODY_create_solid_prism(radius, height, n, basis, &body)` (circumradius, first vertex on +x).
- Volume: `PK_TOPOL_eval_mass_props(1, &body, 0.9, opts, &amount, &mass, cg, mi, &periphery)` with opts = u32 {3, 0x36b4, 0x36b6, 0x36b7, 0, 0, 0, 0, 0x61fb, 0x61fb} (as
  decompiled from mcgeomsld's h20_bodyop); amount = volume (m^3).
- Caution: one build of the harness (a larger `ps_run` frame) made `PK_BODY_hollow_2` ignore its pierce face (a closed cavity, 12 faces) - something reads memory the harness
  does not set (not found). The shell cases therefore check "faces 11" (open) and the script fails on a closed result.

## 2. Chamfer calls (how sld chamfer drives the kernel; offsets from the decompiled frames)
- `PK_EDGE_set_blend_chamfer(1, &edge, range1, range2, NULL, &opts, &n_out, &edges_out)` (FUN_180032890's tail): opts (0x38 bytes) = u32 {1; +8 0x47ea (0x47eb when P+0x19); +0xc 0x47f4;
  +0x10 0x47fe; +0x14 u8 1; +0x18 {0x4809, 0x4813, 0x481c, 0x4827}; +0x28 double 1e-5}.
- `PK_BODY_fix_blends(body, &opts(0x190 bytes), 7 output buffers)` (FUN_180036580): opts version 0x1e plus tokens (see `fix_opts` in ps_oracle.c); the fault token starts 0x47d7.
- `PK_BODY_hollow_2(body, offset, tol, &opts(0x80), &tracking, &result)` (ps_shell_body): opts = u32 version 0xb, n pierce faces, the faces pointer, then tokens (`do_shell`).
  Units are metres (Mastercam divides by 1000 / 39.37...).

## 3. What the real kernel settled
1. **range1 lies on the edge's first fin's face** (`PK_EDGE_ask_first_fin` -> `PK_FIN_ask_face`), range2 on the other. A block edge with ranges (0.01, 0.03): the first-fin face (front) is
   cut 0.01 from the edge, the top 0.03. The token 0x47ea / 0x47eb made no difference on a block. Mastercam's replay also anchors its side byte to the first fin face (chamfer3.c:
   FUN_180277f10 compares the saved reference face with `PK_FIN_ask_face(first fin)` and toggles the side byte). So "Distance 1 lies on the picked face" (ASSUMED in solid_chamfer.md)
   follows: picked = first fin -> side 0 -> range1 = |t| on it; picked = the other -> side 1 -> swapped. **Settled.**
2. **The ranges are NOT lengths along the faces off a right angle; the user's distances are.** With `theta = acos(n1 . n2)` of the faces' outward normals (`ps_get_edge_angle`
   decompiled: the TURNING angle, 60 degrees for a hexagon's 120 degree edge), `phi = pi - theta`, ranges `(|t|, |s|)` = `(|d1 - d2 cos phi| / sin phi, |d1 cos phi - d2| / sin phi)`:
   a hexagon edge with d1 = d2 = 0.01 -> ranges 0.01732; the kernel puts the new vertices exactly 0.01 along each face; d1 = 0.01 / d2 = 0.02 -> 0.01 along the first fin's face and
   0.02 along the other. A raw range of 0.01 gives only 0.005774 along the faces (range * tan(theta / 2)).
   **Port bug found and fixed**: `ocs_chamfer` passed the ranges to OCCT's `MakeChamfer` (which takes lengths along the faces) and used the interior dihedral for theta; on a non-right-angle
   edge the cut was wrong (0.005774 instead of 0.01). It now passes d1 / d2 directly (side byte swapping them) and uses `|pi - interior|` as theta (Distance and Angle: `d2 = sin(a) d1 /
   cos((a - theta) + pi / 2)`; "angle < theta" refusal). Right angles (the block) were never affected.
3. **Corner shapes** with several chamfered edges meeting at a vertex (2 edges, 3 edges, all 12 of a block) are identical to OCCT's: same faces / edges / vertices / volume.
4. **Shell**: a negative offset is inward, positive outward; a block shelled with each face open in turn gives volumes equal to `ocs_shell` for Direction 1 (inward) and Direction 2
   (outward) (sharp corners both ways). Which sign Mastercam passes for Direction 1 is Mastercam's own (sld_shell) - the earlier decode (Direction 1 = inward) stands.
5. Still open: the face order of an edge (OCCT's first face vs PK's first fin) is not the same for every edge (an unequal-distance hexagon edge matched only with the side byte mirrored).
   The port stays self-consistent (the picked face is `ocs_edge_faces`' second face -> side 1 -> d1 on it), so the user-visible rule holds; saved side bytes of picked-edge chamfers
   (`Switch`) are relative to OCCT's order and may be mirrored against Mastercam's for an edge whose PK order differs - only a real Mastercam file can settle that.

## 4. Running it
`tools/tests/ps_oracle_chamfer.sh` (needs the DLL; prints `PS ORACLE CHAMFER / SHELL OK`): 6 single-edge chamfers (block, hexagon / pentagon / octagon prisms, equal and unequal
distances), 3 corner scenes, and the shell volumes. Not run in CI (the DLL is not in the repo).

## 5. ps_oracle: receiving a part and the edge / face order (2026-12-10)
The `--ps` harness of sections 1-4 is not in this repo; `tools/peloader/ps_oracle.c` is a new, separate binary (its own `main`, linked with the
peloader objects minus `peloader.o`; no kernel material). The DLL is `~/mastercam-re/files/pskernel.dll` (never copied into the repo).
```
cd tools/peloader && make ps_oracle
ulimit -v 8000000; ./ps_oracle ~/mastercam-re/files/pskernel.dll --edges PART.x_b   # receive an XT, report every face / edge
./ps_oracle ~/mastercam-re/files/pskernel.dll --block                                # the same report for a PK_BODY_create_solid_block body
PS_FRU_TRACE=1 ...   # log every frustrum call;  PS_SCHEMA_DIRS=a:b   schema folders (default ~/mastercam-re/files and mcamX9 PSLDDATA)
```
An XT of a part: `viewer/occt/xt_extract.py OUT PART.mcx-9` writes `OUT/<part>/sld_N.x_b`.

**Imports** (ps_oracle.c answers them through `pe_import_hook`; win32.c / msvcr_more.c unchanged): `_setjmp` / `longjmp` (register save /
restore in asm, no unwinding), `_dclass`, `strspn`, `strnlen`, `isprint`, `modf`, `strncat_s`, `_localtime64` (UTC), `exit` (logs),
`_controlfp_s` (reports 0x9001f, changes nothing), `_beginthreadex` (refused, logs; not called), `__iob_func` + `printf` / `fprintf` / `fputs`
(MS formats via mcce_rt.c's `vsprintf_s`), `sscanf` (glibc, <= 12 pointers), `freopen` (ignored, logs); KERNEL32 `DisableThreadLibraryCalls`,
`GetProcessTimes`, `Tls*`, `GetModuleHandleA` (`kernel32.dll` -> NULL: called once per run, no visible effect), `CreateEventA` / `SetEvent` /
`ResetEvent` / `WaitFor*` (no-ops). The rest come from the peloader tables (crt2_lookup, mcce_rt.c, win32.c).

**Frustrum** (`PK_SESSION_frustrum_t` = a table of function pointers; slot order as in Parasolid's public frustrum documentation; every other
slot of 64 is a stub that logs `unimplemented frustrum slot N` - none was called): 0 FSTART, 1 FABORT, 2 FSTOP `(int *ifail)`; 3 FMALLO, 4 FMFREE
`(int *nbytes, char **mem, int *ifail)`; 11 FFOPRD `(guise, format, name, namlen, skiphd, strid, ifail)`; 13 FFCLOS `(guise, strid, action, ifail)`;
14 FFREAD `(guise, strid, nmax, buffer, nactual, ifail)` (all arguments pointers). The slot numbers were confirmed by the arguments seen
(slot 11 received the key string). Observed calls for one receive: FSTART x2; FFOPRD guise 4 format 1 key = ours, skiphd 1 (we skip the text
header through the `**END_OF_HEADER` line); FFREAD until a 0-byte read (we answer ifail 4 there - the end-of-file token value is ASSUMED; the
kernel accepted it); FFOPRD guise 6 format 2 key `SCH_26105` skiphd 1 (the part's schema: answered with `sch_26105.s_t` from
~/mastercam-re/files); FFCLOS guise 6, then guise 4 (action 1). The kernel's own schema is 28 (files carry 2700142 / SCH_26105).

**Licence queries (decision LIC-1): none.** No FFOPRD other than guise 4 (the part) and 6 (the schema), no other frustrum slot, no licence
call of any kind was observed in `PK_SESSION_start`, `PK_PART_receive` or the ask functions used; nothing was answered or skipped.

`PK_SESSION_start` options `{u32 version 1, rest 0}` as section 1. `PK_PART_receive(key, opts, &n, &parts)` with mcgeomsld's own options
(`FUN_1800ce6e0`, decomp/mcgeomsld_read.c 579-593: u32 version 6, +4 0x472d, +8 0, +0xc 0x5b90, +0x3c 0x620c, the rest 0; it retries with
0x472c on 0x3a9 and +0xc 0x5b91 on 0x22b): returned 0 at the first try for all four solids of the test part.
PK functions used (public signatures): PK_BODY_ask_faces / ask_edges, PK_EDGE_ask_faces, PK_EDGE_ask_first_fin, PK_EDGE_ask_fins,
PK_EDGE_ask_vertices, PK_EDGE_ask_curve, PK_FIN_ask_face, PK_FIN_is_positive (low byte read), PK_FIN_ask_next_of_edge,
PK_FACE_ask_oriented_surf, PK_PLANE_ask / PK_CYL_ask / PK_CONE_ask / PK_TORUS_ask / PK_SPHERE_ask (each tried in turn), PK_ENTITY_ask_class,
PK_ENTITY_ask_identifier, PK_TOPOL_find_box, PK_VERTEX_ask_point, PK_POINT_ask, PK_MEMORY_free.

Output lines: `F tag id <identifier> surf_class sense centre (box, mm) plane loc / normal (axis x sense) | cyl loc axis r ...`;
`E tag id nfaces face0 face1 firstfin ffface ffpos nextfin nfface fins tag:face... curve_class centre v0 v1`; `SUMMARY` counts.

### 5.1 The experiment: "Probing Example 1_MM.MCX-9" (~/mastercam-re/work/probe/parts)
The part holds four solids (sld_320 / 321 / 322 / 324). Op 1's chain (`cam_cli PART sldchains`: op 1 solid 136, one loop input) has its
correlation loops at z 7.3, x -25 .. 118.4642, y -112.9507 .. 0 = sld_324's top face [inferred: by coordinates; the id 136 -> sld_324 link
was not read]. The XT's own data came from a scratch program over viewer/xt_mesh.c's parser: per EDGE node its node_id, EDGE.halfedge's
LOOP.face node_id, HALFEDGE.sense, and HALFEDGE.other's face. PK edges / faces were joined to the XT by `PK_ENTITY_ask_identifier` =
the node's `node_id` (every PK edge found its XT EDGE node).

| body | faces | edges | 2-face edges | face[0] == first fin's face | first fin positive | (face[0], face[1]) == (EDGE.halfedge face, .other face) | XT halfedge sense |
|---|---|---|---|---|---|---|---|
| sld_320 | 14 | 28 | 28 | 28 | 28 | 28 | all '+' |
| sld_321 | 266 | 752 | 752 | 752 | 752 | 752 | all '+' |
| sld_322 | 13 | 35 | 35 | 35 | 35 | 35 | all '+' |
| sld_324 (op 1) | 135 | 374 | 374 | 374 | 374 | 374 | all '+' |
| `--block` (30 x 20 x 10, kernel-made) | 6 | 12 | 12 | 12 | 12 | - | - |

Observed, 1201 / 1201 edges: **`PK_EDGE_ask_faces` returns face[0] = the face of `PK_EDGE_ask_first_fin` (= XT `EDGE.halfedge`'s loop's
face) and face[1] = the face of the other fin (`HALFEDGE.other`)**; the first fin was positive (`PK_FIN_is_positive`) on every edge and every
XT EDGE.halfedge has sense '+'. Not separable on this data: whether face[0] follows "first fin" or "positive fin" (they never differed).
Sample (sld_324, mm): `E 878 id 59 face0 1082 face1 1084 firstfin 2518 ffface 1082 ffpos 1 ... curve_class 3001 centre -25.0000 -112.9507 -2.7000`.
So `ps_get_edge_faces` (mcgeomsld 0x180048cf0)'s face[0] for an XT-read body = the face of `EDGE.halfedge`'s loop - our reader already has it
(xt_mesh.c `fptr(EDGE, "halfedge")` -> `loop` -> `face`).
Not settled: op 1's stored loop input (edge record id 0x10c6bdb0, the doubles at +8 = -69.4563, -2.8659, 0) matches no edge box centre of any of
the four bodies (in mm, nor x 25.4) - the doubles may not be a centre in the body's frame, or the body at op 1 differs from the stored XT; so
which edge op 1 names, and which face its +4 byte then picks, is still open.
