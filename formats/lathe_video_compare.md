# Lathe tutorial UGglae0T2IE against ours (2026-12-16)
The video (Mastercam 2018, metric, one OD shaft: Face, Rough, Finish, Verify, post) only guides what to decode; it is not a source. Times are the video's.
Ours was tried offscreen with the shaft drawn in a new part (cmd:Lathe) and, for the steps it cannot reach, with the sample ~/mastercam-re/files/lathe.mcam_8.

| Video step | Time | Ours |
|---|---|---|
| Profile: rectangle, offset, trim, fillets, distance | 1:38-6:48 | commands present; not re-tried for this comparison |
| Machine > Lathe > Default | 7:01 | works: group with Lathe Default MM, Files and Tool Settings pages |
| Tool Settings | 7:38 | page works; Material is NONE and its Edit / Select, Sequence # and Adjust feed on arc move are grey |
| Stock Setup page, stock Properties (cylinder, Make from 2 points, margins, preview) | 9:11 | MISSING: the page is left out (LMG-6 (b)) |
| Chuck jaws (clamping method, From stock, Grip on maximum diameter, grip length), tailstock, steady rest, display options | 10:33 | MISSING |
| Tool from the lathe library with pictures | 11:52 | MISSING: only tools already in the part are listed, Show library tools / Select library tool... grey (L-10); a new part has none, so OK stops with "no lathe tool is selected" |
| Feed / speed / CSS / max speed / comment | 12:26 | work; the unit labels say in/rev, in/min also in a metric part (BUG; only the Cutoff page's second feed switches) |
| Coolant, Ref. Points, Misc values | 13:10-13:57 | work since 2026-12-17 (lathe.md 19.6); Home Position Define and Tool Angle grey |
| Face page: entry, rough / finish stepover, passes, overcut, retract, stock to leave | 14:01 | work; Use stock needs a stock (grey in a new part) |
| Compensation type Off (Face, Rough) | 15:52, 19:38 | grey on Face and Finish; Rough not checked here (lathe.md: only "computer" is in the port) |
| Rough: partial chain, depth of cut, min depth, stock to leave, entry / exit, one way | 17:14 | chain and page work; needs a tool |
| Rough: Use stock for outer boundary | 20:05 | grey for Rough (done for Groove: lathe_groove_bdry.md). The shaft needs it: the chain alone has no outer boundary |
| Finish: last chain, passes, stock to leave | 20:57 | page works; needs a tool. "Last" not tried |
| Update stock after each op | tree | NOT DECODED (lathe.md 10): the stock left by Face / Rough is not computed or saved |
| Verify with chuck and stock | 23:15 | refused ("turning is not simulated") |
| Post | 25:26 | refused (P4) |

What does work: on a part that has lathe tools and stock (lathe.mcam_8) a new Face and Finish were made and generated here; new Rough has its own scenes (lrgh_*).
Order proposed: 1 Stock Setup page + lathe library tools, 2 Use stock for outer boundary, compensation type, Ref. Points, Coolant, mm/rev labels, 3 stock update,
4 lathe Verify, 5 lathe post (needs a new decision: P4).
