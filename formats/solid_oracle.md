# Solids checked against Mastercam-written files (2026-11-26)

First outside oracle for the solid work: public tutorial parts saved by Mastercam (resellers' published tutorial sets), kept outside git in
`~/mastercam-re/webparts/` (never commit them: the repository is public and they are not ours). Main sources: mastercam.kz tutorials, cimquest-inc.com "Getting Started with
Mastercam Solids" (2017), mastercam.fi and mastercam.pl exercise sets. eMastercam's training sets (registration; not fetched) are reported to hold more.

## Record round trip (`tools/tests/sld_ops_test.sh OUT PARTS...`, 565 files)
Re-serialised byte for byte, no differences: ops blocks 331 / 331, extrude 727, fillet 120, chamfer 222, body 135, shell 6, primitive 2, Boolean 9, revolve 20, sweep 9.
Not read: 150 solids of old ops versions (< 0x19), and ops whose name fails the strlen + 1 rule (some 2018+ files).

## Geometry (`MCAM_SCHEMA_DIR=DIR tools/tests/sld_oracle_replay.sh OUT PARTS...`)
Each stored history replayed with our kernel from its stored chains, picks and parameters, compared with the stored body: volume (1e-5), box, and the volume of the common
part. 2017 files need sch_28002.s_t (from your own Mastercam installation; here ~/mastercam-re/schema_2017/).

| verdict | solids | meaning |
|---|---|---|
| MATCH | 81 | |
| DIFF | 1 | Puristuslevy-valmis.mcx-9 sld_49: three fillets after a Boolean, +0.1% volume, 68 faces against 128 (its .mcam twin matches) |
| FAIL | 34 | 24: a fillet / chamfer pick the replay could not find (old op versions store other values as pick points; the replay's lookup by record name is incomplete - the test's limit, not shown to be the kernel's); 7 OpenCASCADE chamfer failures or unsupported chain entities |
| NO_BODY | 15 | the stored XT could not be read (13 schemas newer than 2017, 2 xt_occt exceptions) |
| UNSUPPORTED | 40 | op records not readable (newer files), Draft Face, op type 30 |

Matching histories include every Revolve and Sweep that could be compared, Revolve + Boolean Remove of a swept tool, Extrude + Boolean Add + Shell + Fillet (84 faces), a Block history.

## Found and fixed with it
- **Extrude draft direction was reversed**: with Reverse (P+0x44 DraftOutward) off Mastercam narrows the section, ours widened it (3 parts, 7e-3 to 8e-2 off; now 1e-8).
- Chains planar only to the system tolerance (1.7e-7 off) failed "profile face not valid" (13 solids).

## Found, not fixed
- A saved Block: Mastercam writes edge records of kind 0x1e (refs = the two face records) and face records of kind 0x3c (ref1 = face number 1..6), name empty, op +0x40 / +0x41 =
  0 / 12 (as ours). Ours writes kinds 0 / 0x34. Which geometric face each number is needs a second sample or the XT's entity attributes.
- A Boolean's tool solids are stored with an empty XT (history only); ours writes their XT.
- Layouts now confirmed by real files: SldPrimitiveOp block parameters, SldBooleanOp, SldShellOp. New: SldRevolveOp and SldSweepOpV8 are read and written (sld_ops.c); our own
  Revolve / Sweep are still saved as bricks (their face / edge names are not ported). SLD_REVOLVE_PARAMS: +0 type, +8 target, +0x10 axis line, +0x18 pick parameter, +0x20 / +0x28
  angles (radians), +0x30 reverse, +0x40 / +0x48 thin thicknesses.
