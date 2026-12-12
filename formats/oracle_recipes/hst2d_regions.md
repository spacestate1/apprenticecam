# Oracle recipe: 2D High Speed region chains (user decision HST-O1, 2026-12-09)

Two parts built in Mastercam 2017, saved with their toolpaths, used as the reference for the engine's air / containment /
entry chains and open machining chains (cam2d_dyn.c hst_input_refused refuses them today).

## Common setup (both parts)
1. File > New. Machine Type > Mill > Default (metric, "Mill Default MM").
2. Toolpaths > Stock Setup (machine group Properties > Stock Setup): Rectangular, "Select Corners" at (-10, -10) and (110, 70),
   Z = 20, top of stock at Z 0. OK.
3. Every operation below: 2D > Dynamic Mill, tool FLAT END MILL - 10 from the default library (Mill_mm.tooldb).
   Leave every parameter at its default except:
   - Linking Parameters: Depth -5 Absolute (Top of stock 0 Absolute).
   - What the operation's line says (strategy, extension, regions).
   In the Chain Options dialog that opens first, leave "Don't show this dialog again this session" unticked.
4. After all ops: Toolpaths Manager > Select all > Regenerate. Then File > Save As (.mcam).

## Part 1: hst_regions.mcam
Geometry, all at Z 0 in Top plane:
- G1 rectangle (0, 0) - (100, 60)
- G2 rectangle (10, 10) - (70, 50)
- G3 rectangle (85, -10) - (115, 70)
- G5 point (30, 30)
- G6 line (20, 30) - (50, 30)

| op | Machining regions | other role | notes |
|---|---|---|---|
| 1 | G1 | - | baseline, Stay inside |
| 2 | G1 | Containment regions: G2 | |
| 3 | G1 | Air regions: G3 | |
| 4 | G1 | Air regions: the right edge of G1 only (Single chaining) | |
| 5 | G1 | Entry chain: point G5 | after OK, check Entry Motion shows "Center helix on point" ticked; do not change it |
| 6 | G1 | Entry chain: line G6 | after OK, Entry Motion method should read "Custom, use entry chain" |

## Part 2: hst_open.mcam
Geometry: three lines (0, 60) - (0, 0), (0, 0) - (100, 0), (100, 0) - (100, 60) (an open U; nothing else).
Machining region of every op = the U chained as one open chain (start at (0, 60)).

| op | Machining region strategy | Open chain extension to stock |
|---|---|---|
| 1 | Stay inside | None (ignore stock) |
| 2 | From outside | None (ignore stock) |
| 3 | From outside | Tangent |
| 4 | From outside | Shortest distance |
| 5 | Stay inside | Tangent |

## Screenshots (for the dialogs, items B and E)
- Part 1 op 2 and op 3, Part 2 op 3: open the op's Toolpath Type page, click Preview chains, screenshot the graphics window.
- The colour button next to Preview chains: screenshot the dialog it opens.
- Part 1 op 2: on the Toolpath Type page click Select next to Containment regions (the role already has a chain): screenshot the
  Chain Manager, then right-click a chain in it and screenshot the menu.

## Where to put them
~/mastercam-re/oracle/hst2d/ (the .mcam files and the PNG screenshots, any names).
