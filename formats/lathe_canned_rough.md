# Lathe Canned Rough (opcode 202 = 0xca): CLCanRoughTp, decoded and ported 2026-12-17

Source: mclathe.dll 2017 (decomp/mclathe_all.c). Port: viewer/lathe_rough.c `lathe_canrough_gen` (cam2d.c gen_lathe_rough for opcode 202). Oracle:
tien.mcam ids 1 - 6 (a 2018 part). Ids: op +x = record + 0x68 + x.

## 1 What the operation writes
`bnci_lcanrgh` writes two NCI sections under one op id:
1. 1016 with opcode 0xca: the **motion** Mastercam backplots: the stock corner (G0, flag 0x2000), the roughing passes, the semi finish pass, the corner.
2. 1040, 999, then a second header (1016 with opcode 0xc9 = 201) with the **profile** between 1018 and 1019: the start point (twice: before and after the
   1018), the profile's lines / arcs. This is what a post turns into the G71 / G72 cycle.
The app keeps section 1 as the op's moves; the profile is computed and checked (LATHE_CANNED_PROFILE=1 prints it) but has no home yet: the app does
not write lathe NCI (nci_write.c refuses lathe ops) and no lathe cycle post is ported.

## 2 Parameters
| op | type | meaning |
|---|---|---|
| +0x11c2 | i16 | direction: 0 OD, 1 ID, 2 face, 3 back |
| +0x11c8 | f64 | depth of cut |
| +0x11d0 / +0x11d8 | f64 | stock to leave X / Z |
| +0x11e8 | prm_lathe_ee | lead in / out (lead out vec +0x1288) |
| +0x1328 | f64 | retract amount |
| +0x1330 | f64 | entry extension (refused when set) |
| +0x1338, +0x1358, +0x1360 | | plunge removal mode, front angle, its off byte (as the rough's op +0x1358 / +0x1480 / +0x1488) |

## 3 The profile: `find_canned_profile 0x1801ceb80`
build_lctour's AdjustCtourRec with the lead block; a line from / to the retract side added at each end (length nose radius + stock, direction from
`find_canned_retract_direction` by the tool type); apply_maximum_plunge_angle; lthcc1 / lthcc0 in mode 'R' by the nose radius (computer compensation);
minus the tool point op +0x4e8 / +0x4f0; coincident points, arcs shorter than min_arc_length (`short_arcs_to_lines 0x180019170`) and collinear records
(`0x180017470`, FitLine 0x180011a40, 1e-4) removed. `find_canned_stock_corner 0x1801cf710`: the corner of the profile's box by the tool type and the
profile's direction.

## 4 The motion
`make_rgh_op_prm 0x18011d410` copies the op into a Rough record (opcode 0x3c): depth of cut, no overlap, no equal steps, stock to leave, no lead in, lead
out = retract amount * the retract direction, no plunging. `SetAbsRoughingAngle 0x18011b7c0`: 0 / 1 as Rough, 2: -pi/2 ('L'), 3: +pi/2 ('R').
`stock_to_leave_shift 0x1800b1340` moves the profile by the stock to leave; the implied stock boundary runs from the profile's start to its end. Then
RoughArea of the Rough engine with full steps (the remainder in the last one) and **without the last depth** (this +0x519), and
`do_semi_finish_pass 0x18011cfc0` along the shifted profile, with the same retract.
`write_canned_stock_corner 0x1801d1720` (opcode 0xca: flag 0x2000) is written even when the tool is there already (prev_nc_pt set to 1e38).
The rapids: CLNciFmt +0x2940 is armed by RoughArea and by do_semi_finish_pass, so their first rapid runs `add_rapid_pts` (CalcRapidPts on the stock
as cut so far); OpType / GetPlungeDirection read op +0x11c2 for opcode 0xca.

## 5 Refused
Compensation in control / wear; op +0xb68 (stock polygon); entry extension; automatic lead vectors (CalcEEPoints); surface-speed feed; planes other
than Top / the upper lathe tool plane; a profile with more than one section (Mastercam's type II pattern, this +0x528).
