// opdiagram - ours (user decisions LP-1 / LP-3 / LP-4, 2026-11-30): with no asset pack, the toolpath dialog's pictures are
// diagrams drawn here at paint time from the op the dialog edits (pending.p), in this program's own style - 1 px lines,
// fine chevron arrows, a hatched blue section for material, green feed / dashed orange rapid / purple finish moves. Not
// Mastercam's pictures: the pack picture a page asks for (its id) only says WHICH diagram goes in that place; what is drawn
// follows the op's live values (the number of depth cuts, the lead's line / arc, the tab, the stock left, the drill cycle ...).
#pragma once
#include <QRect>
#include <QString>
#include <QPixmap>
class QWidget;

namespace OpDiagram {
// a diagram for the pack picture FILE (e.g. "mcmillres_BMP_25704.png") at r in parent, or nullptr when there is none for it
QWidget *make(QWidget *parent, const QRect &r, const QString &file);
// the Linking diagram: the page's row for level i (0 Clearance, 1 Retract, 2 Feed plane, 3 Top of stock, 4 Depth)
void setRow(QWidget *diagram, int i, QWidget *row);
// the point-based Toolpath Type page's list images (opmanres PNG 25062..25066), drawn; null for any other id
QPixmap typeIcon(int opmanresId);
// repaint every diagram (the dialog's refresh after an edit)
void updateAll();
}
