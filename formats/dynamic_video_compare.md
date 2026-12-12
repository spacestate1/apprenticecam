# 2D Dynamic Mill: Mastercam 2017 dialog vs apprenticeCAM (dyn-video, 2026-12-05)

Videos guided where to look only (user rule 2026-12-05); every "Mastercam" cell below is from the 2017 resources /
decompile (mcmillres / mccoreres templates in exports/, decomp/mcmill_all.c), never from a video. Citations "video id
mm:ss" say where the page was seen. Notes with the video detail: ~/mastercam-re/work/videos/dynamic_notes.md and
dynamic_compare.md (outside git).

Versions seen: CamInstructor "Every Parameter" 1-5 = Mastercam 2017 (title bar "Mastercam Mill 2017",
u2HslwP-7P4 00:40, Xmdx7oONUcE); "Chaining" 1 and 3 = Mastercam 2017 (title bar not visible; "my mcam2017" folder in the
"Enter new NC name" path, GNaXqau84Fs 00:31, xZmGjgrBiik 00:45), "Chaining" 4 = Mastercam 2017 (inset clip with the title bar
"Mastercam Mill 2017", baXztGhm2sU 01:15), "Chaining" 2 = 2017-style ribbon (title bar not visible; same part as the 4's
inset) (re-read 2026-12-09, was: "Every Parameter" 1-5 and "Chaining" 1 = Mastercam 2017 (title bar "Mastercam Mill 2017",
u2HslwP-7P4 00:40, Xmdx7oONUcE); "Chaining" 2-4 = 2017-style ribbon (title bar not visible: 2017 or later)); DFnkSAHNrWs =
Mastercam Mill 2017 (Demo/HLE); mQVyVw6aEhY = Mastercam X9 (Korean build); 8qXvD0iJIMY / ZUPBiOP6akU = machine footage
only. No later-than-2017 feature was seen.

Columns: control id (template), Mastercam 2017 source, ours before -> after this branch. "same" = same label, items,
default and enable rule.

## Counts (after this branch)

| page | same | differs | missing | ours only |
|---|---|---|---|---|
| Chain Options dialog 25671 (new op) | the rest: panel 657 as on 2783 + OK / Cancel / 3355 (dyn-chains) | 0 | 4 (Help, Chain Manager path, Preview, colours) | 0 |
| Toolpath Type 2783 + Chain geometry 657 | 19 | 0 | 5 (style list, picture, Chain Manager path, Preview, colours) | 0 |
| Cut Parameters 3205 | 19 | 1 (Tip comp) | 1 (ISCAR HEM stepover combo) | 0 (was 1) |
| Entry Motion 3219 | 16 (dyn-chains: item 6, chain count, De-select) | 2 (Center helix, Entry feeds / speeds) | 1 (Select... = Chain Manager) | 0 |
| Depth Cuts 25602, Break Through 25599, Linking, Home / Ref., Arc Filter, Planes, Coolant, Canned Text, Misc | template pages, not re-audited here (same templates as the other 2D ops) | | | |
| Tool page | ISCAR HEM check / HEM factor (prm_hem) | | missing | |

## Chain Options dialog (mcmillres 25671 "Chain Options", CHST2DChnOptionsDlg, embeds 657)

| item | Mastercam 2017 | ours |
|---|---|---|
| shown at a new 2D HST op before any chaining | FUN_1801ba400 (mcmill_all.c l.306303): `if (DAT_1804a2284) FUN_1802d0b50(1)` = modeless 25671 with get_event loop (l.490609-490690); GNaXqau84Fs 00:45 | **missing**: ~~missing~~ -> **ported (dyn-chains)**: core_ui cui_hstchopt.c + Qt hstchoptdlg.cpp; the op exists first (open_params), the dialog's Select buttons chain with their role, OK / Cancel then the op dialog with the depth of the first machining chain (FUN_1801ba400 get_chain_depth) |
| "Don't show this dialog again this session" 3355 | DDX FUN_1802d0620 (+0x1550); OK FUN_1802d0930 l.490585: clears DAT_1804a2284; shown only for the new-op call (+0x1560, FUN_1802d0680) | **ported**: cleared for the session; the next new op opens the op dialog with no chains |
| OK | FUN_1802d0930: op 0x14ff / 0x1761 from the panel, FUN_1802cdc70 (entry chain -> entry method 5, or a point entry chain -> method 0 + Center helix on point) when +0xc2d0 | **ported** (point chain = one point entity: PENDING DYN-V3); Cancel FUN_1802d06f0 writes nothing; Help greyed |
| Geometry (Toolpaths Manager) | hmm2d_geom_dialog l.306290 -> FUN_1802d0b50(0, 0, 0) | missing (our op "Geometry" re-chains as before) |

## Toolpath Type page (2783) / Chain geometry panel 657 (CHST2DChnGeomDlg)

| control | Mastercam 2017 | ours before -> after |
|---|---|---|
| page | MillToolpathTypePage 2783: style list 25468, picture 2201, panel 657 in static 3443 (FUN_1801a1xxx, l.290430) | whole page greyed -> **panel 657 shown** (style list and picture not drawn) |
| 3353 / 1168 / 3416 / 3417 / 1170 counts | "(%i)" (DAT_1803370d8) of the op's chains by role 0 / 4 / 6 / 7 / 5 (FUN_1802cf8d0, FUN_1802cf760) | missing -> **same** |
| 3354 / 1172 / 3413 / 3418 / 1173 Select | role has no chain: FUN_1802cddc0 = chain_it_point with mccoreres 10208 / 10209 / 10211 / 10217 / 10210, save_chain(role); else chain_edit (Chain Manager) | missing -> **same for an empty role**; with chains: greyed (Chain Manager NOT PORTED) |
| 1186 / 1187 / 3414 / 3419 / 1188 Remove | delete_op_chain(op, role) | missing -> **same** |
| enable rule | FUN_1802ce0b0: machining always, the rest with style 0 / 1 (and the op not locked) | **same** (lock not modelled) |
| 3433 / 3434 Stay inside / From outside | record 0x1567 (op 0x14ff), init l.489473, written FUN_1801a1ed0 | ours-only combo on page 3205 -> **radios here**; live for Dynamic Mill (Area Mill from outside = Core Roughing, refused: greyed) |
| 636 / 632 / 635 Open chain extension to stock | record 0x17c9 (op 0x1761), default 0 None | shown; live since 2026-12-09 (Dynamic Mill closes an open machining chain with a line for None; Tangent / Shortest refused, formats/hst2d_regions_decode.md P2) |
| 1174 Preview chains / 25114 colours | run_hst2d_chn_prvw (FUN_1802ce380) / FUN_1802d0450 | 25114 + dialog 25672 ported 2026-12-09 (cui_hstprvw.c, chainmgrdlg.cpp HstColorsDlg; colours = config 5057..5060 of the user's mcamxm.config); Preview chains: decode formats/hst2d_preview_decode.md, not ported yet |

Engine: avoidance chains (role 4) generate (existing port); air (6), containment (7), entry (5) chains are refused at
generation with a NOT DECODED message (cam2d_dyn.c, unchanged); open machining chains refused (unchanged).

## Cut Parameters (3205 HSTDynPockParamsPage) - u2HslwP-7P4 01:55

| control | Mastercam 2017 | ours before -> after |
|---|---|---|
| 3328 Cutting method Climb / Conventional / Zigzag, 1310 Tip comp, 953 Approach distance, 3356 start location (8 items), 3420 First pass offset, 3418 First pass feed reduction, 2078 Stepover %, 3199 Min toolpath radius %, 3203 / 3204 / 986 / 3205 Gap size, 3200 Micro lift distance, 616 Back feedrate, 3202 retract combo (5 items), 3357 Cut order optimization None / Material / Air, 927 / 928 stock to leave | opdlg_fields.tsv rows 3205 | same (labels, items, defaults Inch / MM, rules) |
| 615 Stepover distance | live; kill focus FUN_180168180: % = dist / max(D, tol) x 100 | greyed -> **live** |
| 3198 Min toolpath radius distance | live; FUN_1801682b0: dist raised to GetMinRadK(D/2) = 0.025 D, % = dist / D x 100 | greyed -> **live** |
| 3199 % | FUN_180168370: below 0.025 D -> dist = 0.025 D, % = 2.5 | no clamp -> **clamped** |
| 3438 Conventional feed rate | shows the op feed while record 0x17d0 <= 1e-5 (FUN_180167050); enabled with Zigzag only | showed "0" -> **shows the feed** |
| 1310 Tip comp | enabled | differs: greyed (our HST engine does not take record 0x2f8) |
| Machining region strategy combo | not on this page (it is 657's radios) | ours-only -> **removed** |
| ISCAR HEM stepover combo 5 / 7 / 10 % | HST2DCutParametersPageBase::SetHemCtrls (FUN_180168640 l.252447, prm_hem at op +0x3788) with the Tool page's ISCAR HEM | missing (NOT PORTED; LoadDynPockParm already takes record 0x1730 when 0x1698 / 0x1699) |

## Entry Motion (3219 HSTEntryMotionPage) - fKfEoLWYLSU 00:44-04:46

| control | Mastercam 2017 | ours |
|---|---|---|
| 3206 items | 6: ... Medial, "Custom, use entry chain" (template combo strings) | ~~differs~~ -> **same** (DYN-V1 answered, dyn-chains): all six; 5 without an entry chain stops at generation with mcmillres 0x13c |
| 1004 / 3210 / 3211 / 3226 show / enable by method (FUN_180169600) | decoded | same |
| 3214 Z clearance, 3215-3218 plunge angle / entry pitch radios | decoded | same |
| 3226 Center helix on point | record 0x16be (flag 0x100000) | differs: greyed NOT DECODED (only acts on a point entry chain, refused) |
| 3219 Entry feeds / speeds + 986 / 3212 / 3213 | record 0x16bc (+0x40000000), ramp feed 0x1668 | differs: greyed NOT DECODED |
| 3207 chain count, 3208 Select... / 3209 De-select... | message map FUN_180169750: 3207 "(%i)" role-5 count FUN_18016afd0; 3209 FUN_18016a430 delete_op_chain(op, 5); 3208 FUN_18016a800 chain_edit(this, 5) = Chain Manager | **dyn-chains**: count and De-select ported; Select... greyed (Chain Manager NOT DECODED) |
