# 2D HST Peel Mill / Dynamic Contour / Area Mill: tutorial videos vs apprenticeCAM (hst-other-video, 2026-12-09)

Videos guide decoding only (user rule 2026-12-05). Nothing here is a source to port from: a "video" cell only says what to
look for in the decompile / resources. Citations are "video id mm:ss". Per-video notes, capture method (resolution, still-frame
selection) and frames: ~/mastercam-re/work/videos/hst_other_notes.md and ~/mastercam-re/work/videos/<id>/ (outside git).
"Ours" = the scene dumps in tools/tests/golden/op (pw_peel_mill, rt_peel_hst, rt_dctour_hst, rt_dctour_b9_pages, pw_area_mill,
rt_area_b9_cut, gen_area_mill) and the code they come from (viewer/core_ui/cui_opdlg.c, viewer/cam2d_dyn.c, viewer/cam2d_area.c).

Versions seen (all **Mastercam 2017**, title bar "Mastercam Mill 2017" unless noted):
| id | toolpath | version / units | used for |
|---|---|---|---|
| CZ-KCXxU5TA | Peel Mill | 2017, metric, 854x480 | Toolpath Type, Depth Cuts, Finish Passes, Linking, chaining, result (Cut Parameters not shown) |
| Pyki1OzGq08 | Peel Mill | 2017, metric, 720p | Toolpath Type with 2 chains, **Cut Parameters**, result |
| UUpiUNLYK58 | Dynamic Contour | 2017, metric, 720p | Chain Options, Toolpath Type, Cut Parameters, Contour Wall, result |
| BtVxIGBvNmo | Area Mill | 2017 ribbon (title bar cropped), metric, 720p | Chain Options, Toolpath Type, Cut Parameters, Transitions, Linking, From outside result |
| 6ccoTf51qhQ | Area Mill | 2017, metric, 720p | Cut Parameters on a fresh op (12 mm tool) |
| Rw19vzIKDkI | Area Mill | 2017, metric, 720p | Trochoidal Motion page |
| Bm0d7iDSBcM | (Dynamic Mill + Dynamic Contour) | 2017 per title; phone footage of a projector | not used: no still frame in its Dynamic Contour part, unreadable at 13:59-16:00 |

No X9 / 2018 footage was needed. Status words in "ours": **same**, **ported** (live and matching), **greyed** (shown, disabled),
**refused** (the engine stops with a NOT DECODED / error message), **missing** (not drawn), **ours-only**.

## 1. Peel Mill (op 134 style 3, Cut Parameters 2784)

| feature | video (id time) | ours | notes |
|---|---|---|---|
| Chaining: Chain Options dialog | none for Peel: Chaining dialog -> op dialog (CZ-KCXxU5TA 02:36-02:40) | same (cui_chain.c `hco_new_op`: Dynamic / Area / Dynamic Contour only) | |
| Chain geometry panel on Toolpath Type | Machining regions select / remove live; strategy, extension, other roles, Preview chains, colours grey (CZ-KCXxU5TA 02:40; Pyki1OzGq08 09:43 with "(2)") | same (FUN_1802ce0b0 rule: style 3 -> machining only) | |
| Toolpath Type list + picture | five icons + peel picture (CZ-KCXxU5TA 02:40) | list + picture shown (pw_peel_mill page 1) | rt_peel_hst's tree marks "Toolpath Type(grey)" in that (older) scene only |
| Tree | Toolpath Type, Tool, Holder, Cut Parameters > Depth Cuts, Finish Passes (+ Lead In/Out), Break Through; Linking > Home / Ref.; Arc Filter ... Misc Values; no Stock (CZ-KCXxU5TA 02:40) | same items and order | Holder greyed in ours (all ops, Holder page not ported) |
| Tree "disabled" icons | Depth Cuts, Finish Passes, Break Through red at open (CZ-KCXxU5TA 02:40, Pyki1OzGq08 09:43) | only Depth Cuts "(disabled)" | **mismatch** (all three toolpaths), see ranked list item 4 |
| 3330 Cutting style | "Dynamic peel" (Pyki1OzGq08 12:47) | same items / default; "Peel" refused (bnci_peel NOT DECODED) | video never selects "Peel" |
| 3328 Cutting method | Climb (Pyki1OzGq08 12:47) | same | |
| 1310 Tip comp | Tip, **enabled** (Pyki1OzGq08 12:47) | greyed (engine does not read 0x2f8) | same reason as Dynamic Mill (dynamic_video_compare.md) |
| 953 Approach distance | 0.0 enabled (Pyki1OzGq08 12:47) | same (0) | |
| 3438 Conventional feed rate | 0.0 grey with Climb (Pyki1OzGq08 12:47) | same (grey, Zigzag rule FUN_180179de0) | video shows 0.0, ours "0" (Dynamic Mill's page shows the op feed: check FUN_180167050 equivalent on 2784) |
| 2078 / 615 Stepover % / distance | 25.0 % 5.0 for D 20, distance edit **enabled** (Pyki1OzGq08 12:47; 13.0 % -> 2.6 at 13:03) | % live; 615 **greyed** | **mismatch**: 3205's 615 / 3198 were made live in dyn-video; 2784 still grey |
| 3199 / 3198 Min toolpath radius | 10.0 % 2.0, distance **enabled** (Pyki1OzGq08 12:47) | % live; 3198 **greyed** | as above |
| 3200 / 616 Micro lift | 0.25 / 2500.0 (Pyki1OzGq08 12:47) | same (0.25 / 2500) | |
| 3393 / 625, 3394 / 623 Extend Entry / Exit | unticked, distances grey 0.0 (Pyki1OzGq08 12:47) | same | |
| 631 / 633 / 634 / 618 Single chain only | Center selected; all grey with 2 chains; Slot width 60.0 for D 20 (Pyki1OzGq08 12:47) | live only for 1 chain (cui_opdlg.c, "[inferred]" from FUN_18017ab60) | video agrees with the inferred rule (2 chains -> grey); slot width 3 x D in both (ours 30 for D 10) |
| 927 / 928 stock to leave | 1.0 / 1.0 (Pyki1OzGq08 12:47) | same | |
| page picture | large peel picture top right, changes with the focused field (Pyki1OzGq08 12:47 vs 13:03) | missing ("no picture") | |
| "Unverified (ours)" label | - | ours-only (decision dec2) | |
| Depth Cuts 25602 | Depth cuts, Max rough step, # Finish cuts, Finish step, Subprogram, Abs / Inc, Tapered walls, Taper angle; **no** Use island depths / Island taper angle / Island facing (CZ-KCXxU5TA 03:17) | same controls, but **ours also draws the labels** 1468 "Island taper angle", 1239 "Overlap:", 1240 "%", 1237 "Stock above islands:" without their edits (pw_peel_mill page 6) | **mismatch** (stray labels) |
| Finish Passes 2833 | Finish pass ticked: Number of passes 1, Spacing 10.0, Feed rate / Spindle speed override, Machine finish passes only at final depth, Cutting method Climb, Compensation type "Computer"; **no "Keep tool down"** (CZ-KCXxU5TA 03:49) | page greyed; 637 "Keep tool down" drawn; 1290 Compensation type "0 - NOT DECODED"; generation refuses finish passes (FUN_180094540) | **mismatch**: video uses a finish pass on the first exercise |
| Lead In/Out 3013 | not opened | greyed | |
| Linking | Retract 6.0 Abs, Feed plane 3.0 **Absolute**, Top of stock 0.0 Abs, Depth 0.0 Inc (CZ-KCXxU5TA 04:17) | same (pw_peel_mill: Feed plane Absolute) | Area Mill's is Incremental in both (below) |
| Result | peel passes fill the slot between the two picked walls' edges along the S curve, + finish pass (CZ-KCXxU5TA 04:22-04:43); trochoid-like loops along the chain, leaving the stock at both ends (Pyki1OzGq08 15:17) | generated (gen_peel_mcce), "Unverified"; finish pass refused | no NCI to compare; the videos show shape only |

## 2. Dynamic Contour (op 134 style 2, Cut Parameters 3205, Contour Wall 3299)

| feature | video (id time) | ours | notes |
|---|---|---|---|
| Chain Options dialog at a new op | shown before chaining, title "Chain Options", Machining regions only live, "Don't show this dialog again this session" (UUpiUNLYK58 02:18, 02:42) | ported (cui_hstchopt.c) | Machining regions **Remove looks enabled at (0)** (02:18): ours needs a chain (`hst_push_live`); item 6 |
| Toolpath Type panel | strategy / extension / other roles / Preview chains / colours grey (UUpiUNLYK58 02:48) | same (style 2) | |
| Tree | ... Cut Parameters > Contour Wall, Depth Cuts (red), Finishing (red) > Lead In/Out (red), Break Through (red) (UUpiUNLYK58 02:48) | same items; only Depth Cuts "(disabled)" | item 4 |
| 3328 Compensation direction | "Left" + arrow picture (UUpiUNLYK58 03:29) | same items Left / Right, default Left; picture 1359 shown | |
| 1310 Tip comp | Tip, enabled (03:29) | same (live on 3205 for Dynamic Contour) | |
| 953 / 3356 Approach distance / start | 12.0 + "Bottom left" (03:29) | same (12, Bottom left) | |
| 3420 First pass offset | 0.0 (03:29) | same | |
| 3418 First pass feed reduction | 0.0 %, **enabled** with First pass offset 0.0 (03:29) | **greyed** | check the 3418 enable rule (FUN_180167720 / FUN_180167a40) |
| 3437 / 3438 Conventional feed rate | **neither label nor edit** shown (03:29: gap between the rows) | label 3437 drawn, edit 3438 not drawn | **mismatch** (stray label) |
| 2078 / 615, 3199 / 3198 | 25.0 % 1.25, 10.0 % 0.5 for D 5, all enabled (03:29) | same (live since dyn-video) | |
| Gap size 3203 / 986 / 3204 / 3205 | % of tool diameter selected, **100.0**; Distance 5.0 grey (= D) (03:29) | % selected, **500**; Distance 75 grey | **check against decode** (default 0x16xx gap % of the default op record / page init) - not "fix to video" |
| Micro lift 3200 / 616 | 0.25 / 2500.0 | same | |
| 3202 retract | Never | same | |
| 3357 Cut order optimization | Material | same | |
| 927 / 928 | 1.0 / 1.0, set to 0 by him at 03:44-03:46 | same defaults | |
| page picture | large picture of the contour toolpath top right (03:29) | missing | |
| 90008 / "Unverified (ours)" | - | ours-only | |
| Contour Wall 3306 / 3307 / 3308 | Radius of tool that shaped the stock 0.0, Min toolpath radius that shaped the stock 0.0, Stock thickness 0.025 when first shown (03:49-03:51) + large picture | same three fields, 0 / 0 / 0.025 (rt_dctour_b9_pages); picture missing | the 0.025 matches ours; whether he typed it before 03:49 is not visible |
| Finishing 3301 | not opened (tree: disabled) | greyed; finish refused at generation | |
| Result | a thin band along the closed pocket walls (cross + round pocket) (04:01-04:29, verify 04:40-04:57) | generated for closed chains (gen_dyncontour_mcce), "Unverified" | closed solid loop - the case we generate |

## 3. Area Mill (op 134 style 1, Cut Parameters 379)

| feature | video (id time) | ours | notes |
|---|---|---|---|
| Chain Options dialog | shown for the new op; strategy Stay inside / From outside and Open chain extension **enabled**; every Select and **every Remove enabled even at (0)**; Preview chains + colour swatch enabled (BtVxIGBvNmo 03:21) | ported; 3433 / 3434 **greyed** for Area (From outside = Core Roughing, refused); Remove greyed at (0) | strategy grey = our refusal (known); Remove at (0): item 6 |
| Toolpath Type panel | From outside selected, Avoidance (1), Machining (0) (BtVxIGBvNmo 03:33) | see above | |
| Tree | Toolpath Type, Tool, Holder, Stock (red), Cut Parameters > Depth Cuts (red), Trochoidal Motion (red), Transitions, Break Through (red); Linking > HST Leads, Home / Ref. (BtVxIGBvNmo 03:33; 6ccoTf51qhQ 02:54) | same items; only Depth Cuts "(disabled)" | item 4 |
| 2205 Cutting method | Climb | same (Climb / Conventional) | |
| 1310 Tip comp | Tip, **enabled** (BtVxIGBvNmo 04:25; 6ccoTf51qhQ 02:54) | greyed | |
| 25412 Corner rounding + 2211 / 313 / 315 | unticked; Max radius **0.4** (D 8) / **0.6** (D 12), Profile tolerance **0.08** / **0.12**, Offset tolerance 0.0, all grey (BtVxIGBvNmo 04:25; 6ccoTf51qhQ 02:54) | unticked; 2211 "0 - NOT DECODED", 313 "0 - NOT DECODED", 315 0, grey | **check against decode**: the shown values scale with D (0.05 D, 0.01 D) in both videos; ours 0 |
| 2216 / 2206 / 2207 XY stepover | fresh op: **45.0 % / Min 2.97 / Max 5.4** for D 12 (6ccoTf51qhQ 02:54); 45 % / 1.98 / 3.6 for D 8 (BtVxIGBvNmo 04:25); after 30 %: 1.32 / 2.4 (04:30) | **45 / Min 4.95 / Max 9** for D 10 (pw_area_mill, rt_area_b9_cut) | **check against decode**: the video values are Max = % x D, Min = 0.55 x Max for the op's tool (our kill-focus port FUN_1801892a0 gives the same after a % edit); ours shows the default record's 0x1590 / 0x1598 unchanged for the new tool - look for the MapToDlg FUN_180188b20 / tool-change path that recomputes them |
| Keep tool down within 2346 / 2348 / 2350 / 2352 | % of tool diameter selected **100.0**, Distance **= D** (8.0 / 12.0) grey (BtVxIGBvNmo 04:25; 6ccoTf51qhQ 02:54) | % selected **500**, Distance **75**, all greyed NOT DECODED | **check against decode** (defaults and the linker LinkMaxStayOnSurface are NOT DECODED) |
| 927 / 928 + picture | 1.0 / 1.0; the stock picture redraws without wall arrows when walls = 0 (BtVxIGBvNmo 04:34) | same values; picture static | |
| Trochoidal Motion 1343 | Off selected, all 0.0 grey (Rw19vzIKDkI 03:00); Minimize burial enables all; message "The loop percentage must be between 5% and 100%" (03:18); his values 80 / 50 = 6.0 / 50 / 25 = 3.0 / 70 (03:42); "=" boxes read-only | Off, all 0, **whole page greyed** (record 0x15ce trochoidal post-step refused at generation) | defaults agree (Off, 0); the 5..100 % validation is a lead for the page's kill-focus handler |
| Transitions 2826 | Entry method Profile ramp (default) / Entry helix **both live**; Radius grey with ramp, live with helix; Note text; Entry feed rate Plunge rate (default) / Feed rate **live**; Z clearance, Plunge angle, Preferred profile length, Skip pockets smaller than, all **0.0 live**; big picture switches ramp / helix (BtVxIGBvNmo 04:38, 04:48) | only 1007 Preferred profile length live; 25173 / 25164 / 1004 / 1005 / 1006 / 1008 greyed NOT DECODED; feed radios greyed | **mismatch** (helix entry, ramp Z, linking NOT DECODED) |
| HST Leads 25603 | not opened | Vertical arc entry / exit, greyed | |
| Linking | Retract 6.0 Abs, Feed plane 3.0 **Incremental**, Top of stock 0.0 Abs, Depth -> Absolute by him (BtVxIGBvNmo 04:50-04:56) | same defaults (gen_area_mill: Feed plane Incremental) | |
| Result: From outside + avoidance = part outline | passes only outside the part, entering from outside the stock in the notches, several depths, retracts between regions (BtVxIGBvNmo 05:24-05:38) | **refused** ("Area Mill Core Roughing (from outside) ... NOT DECODED", cam2d_dyn.c) | the main use in that video |
| Result: Stay inside, machining + avoidance (6ccoTf51qhQ 03:47-04:53) | pocket offsets avoiding the bosses | generated (gen_area_hmm; islands as one component: NOT PORTED per area_mill.md 11.5) | |

## 4. Mismatches worth decoding next (ranked)

1. **Area Mill From outside (Core Roughing)** - the whole op of BtVxIGBvNmo 03:33-05:38 is refused by us (area_mill.md 11.7 item 1:
   McHmm FUN_1802ef450 pass region). The video gives a shape to check an eventual port against (passes only outside the
   avoidance outline, entries from outside the stock).
2. **Area Mill XY stepover Min / Max on a new op** - video: Max = % x D, Min = 0.55 x Max for the op's tool (6ccoTf51qhQ 02:54,
   BtVxIGBvNmo 04:25); ours shows 4.95 / 9 for D 10. Find where 2017 recomputes 0x1590 / 0x1598 at MapToDlg / tool change
   (FUN_180188b20 and the tool page's notify); these feed MinOffset / MaxOffset of the engine, so this changes toolpaths.
3. **Peel Mill finish passes** - used in CZ-KCXxU5TA 03:49 (1 pass, spacing 10.0, Computer comp); ours greys 2833 and refuses
   (FUN_180094540 NOT DECODED). Also 1290 "Compensation type" items NOT DECODED (video value "Computer").
4. **Tree "disabled" icons** (all three toolpaths) - Mastercam marks Finish Passes / Finishing / Lead In/Out / Break Through /
   Stock / Trochoidal Motion red at open (CZ-KCXxU5TA 02:40, UUpiUNLYK58 02:48, BtVxIGBvNmo 03:33); ours marks only Depth
   Cuts. Cheap: find the tree-state call each page's check box drives (the same one Depth Cuts uses).
   **DONE 2026-12-09 (hst-ui)**: each page's IsPageDisabled (vtable +0x3e8): Stock FUN_18014a220 (0x17b8), Depth Cuts FUN_180148140
   (0x868 / 0x1740), Finish Passes FUN_180149890, Finishing 0x18016d640 (0x1241), Lead In/Out FUN_180171300 (0x8f0), Break Through
   0x180150dd0 (0x13d0), Trochoidal mccore 0x1803b6230 (rec 0x16e0 byte) - hst2d_dialog_states.md 1.
5. **Peel 2784 enables**: 1310 Tip comp and the distance edits 615 / 3198 are live in Pyki1OzGq08 12:47; ours greys them. The
   2784 kill-focus handlers (cf. 3205's FUN_180168180 / FUN_1801682b0 / FUN_180168370) need their own addresses.
   **DONE 2026-12-09**: FUN_18017a340 (615) / FUN_18017a460 (3198) / FUN_18017a520 (3199), named by FUN_18017aa30 (dialog_states 2).
6. **Remove buttons at count 0** - enabled in Mastercam (BtVxIGBvNmo 03:21, UUpiUNLYK58 02:18); ours `hst_push_live` requires a
   chain of the role. Re-read FUN_1802ce0b0: the count condition may be ours. **DONE 2026-12-09**: no count condition (dialog_states 3).
7. **Area Transitions 2826** - helix entry, feed radios, Z clearance, plunge angle, skip pockets are all live in BtVxIGBvNmo
   04:38-04:48; ours greys all but 1007 (McHmm helix entry / ramp Z / linking NOT DECODED).
   2026-12-09 (area_mill.md 11.8): plunge angle 1006 (degrees) and the feed radios live; helix, Z clearance, skip pockets decoded in
   part and still greyed.
8. **Area Trochoidal Motion 1343** - live with Minimize burial in Rw19vzIKDkI 03:18-03:42 (mccore trochoid post-step, record
   0x15ce, refused by us); the "5% .. 100%" message locates the validation handler.
9. **Dynamic Contour 3418 First pass feed reduction** enabled with offset 0 (UUpiUNLYK58 03:29); ours grey. **DONE 2026-12-09**:
   FUN_180167720 l.251798 enables it for every style (dialog_states 4).
10. **Stray labels**: Peel Depth Cuts 1468 / 1239 / 1240 / 1237 (CZ-KCXxU5TA 03:17 has none); Dynamic Contour Cut Parameters
    3437 "Conventional feed rate" (UUpiUNLYK58 03:29 has none); Peel Finish Passes 637 "Keep tool down" (CZ-KCXxU5TA 03:49
    has none). Check the pages' ShowWindow lists for these ids. **DONE 2026-12-09**: FUN_180147e30, FUN_180168b70 (3437 = 0xd6d),
    FUN_180149450 (637 hidden) - dialog_states 5.
11. **Page pictures** - big preview pictures on 2784 / 3205 (Dynamic Contour) / 3299 / 2826 / 2833, focus-dependent on 2784
    (Pyki1OzGq08 12:47 vs 13:03) and value-dependent stock pictures (BtVxIGBvNmo 04:34); ours draws none of these.
    **DONE 2026-12-10 (leftovers)**: hst2d_dialog_states.md 8 (focus / click handlers from the message maps; 379's stock picture
    already followed the values).

## 5. Defaults / values the videos show that our goldens contradict - check against decode (never "fix to video")

| field | video | golden | golden file |
|---|---|---|---|
| 379 2206 / 2207 XY stepover Min / Max (45 %) | 0.2475 D / 0.45 D (2.97 / 5.4 at D 12, 6ccoTf51qhQ 02:54; 1.98 / 3.6 at D 8, BtVxIGBvNmo 04:25) | 4.95 / 9 at D 10 | pw_area_mill.txt, rt_area_b9_cut.txt page 5 |
| 379 2211 Max radius | 0.05 D (0.4 / 0.6) | 0 (NOT DECODED) | same |
| 379 313 Profile tolerance | 0.01 D (0.08 / 0.12) | 0 (NOT DECODED) | same |
| 379 2350 / 2352 / 2348 Keep tool down within | % selected, 100.0; Distance = D | % selected, 500; Distance 75 | same |
| 3205 3204 / 3205 / 986 Gap size (Dynamic Contour) | 100.0 %, Distance 5.0 = D (UUpiUNLYK58 03:29) | 500 %, Distance 75 | rt_dctour_b9_pages.txt page 5 |
| 3205 3418 First pass feed reduction enable (Dynamic Contour) | enabled, offset 0 | greyed | rt_dctour_b9_pages.txt page 5 |
| 2784 3438 Conventional feed rate value | 0.0 (grey) | 0 (grey) | agrees - noted only because 3205 shows the op feed (FUN_180167050) |
| 2833 637 "Keep tool down" presence (Peel) | absent | drawn | pw_peel_mill.txt page 7 |
| 2833 1290 Compensation type | "Computer" | "0 - NOT DECODED" | pw_peel_mill.txt page 7 |

**2026-12-09 (hst-ui, formats/hst2d_dialog_states.md 6)**: 1290 DONE (mccore CCutterCompComboBox::InitMill 0x18016b8e0: Computer /
Control / Wear / Reverse Wear / Off, index = rec 0x5d0). 637 DONE (hidden). 3418 DONE (live). The 379 Max radius / Profile tolerance /
Keep tool down and 3205 Gap rows: mccore ToolPageBase::Recalc 0x18088adc0 case 0x86 (on a tool pick: 0.05 D, 0.01 D, distance D,
100 %), ported on a tool pick; a new op's values at open stay the record's (whether the dialog runs GetToolProperty at open: NOT
DECODED). The 2206 / 2207 rows at a tool pick: Recalc then FUN_180189aa0 (unchanged).

Agreeing values worth recording (no action): Peel stepover 25 % / min radius 10 % / micro lift 0.25 / back feed 2500 / slot
width 3 D / Feed plane Absolute; Dynamic Contour Approach distance 12 + Bottom left, Contour Wall 0 / 0 / 0.025, Left; Area
Mill 45 %, Climb, Feed plane Incremental, Trochoidal Off with zeros. Peel Finish Passes spacing: 10.0 at D 3 in CZ-KCXxU5TA
03:49 and 10 at D 10 in ours - suggests a fixed default, but the video field has the edited (yellow) background, so unconfirmed.
