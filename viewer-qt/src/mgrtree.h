// mgrtree - the managers' tree control (a QTreeWidget that draws the Windows tree view's lines and buttons itself) and our
// user-settable manager colours (user decision MGR-COL-1).
//
// Lines / buttons: Mastercam's Toolpaths and Solids managers are SysTreeView32 controls whose dialog templates ask for
// TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT (opmanres dialog 145 "Toolpaths" control 197 and dialog 148 "Solids" control
// 199, both style 0x5091082f; mastercam.dll ToolpathMgrBar ctor @180497250 = CDialog IDD 0x91, SolidsMgrBar ctor @180486570 =
// IDD 0x94 with DDX_Control(0xc7) in its DoDataExchange @180486740; no TVM_SETLINECOLOR / SetWindowTheme / style change at run time
// was found in mastercam.dll; formats/mcamui_dialogs.md "Tree lines"). Qt's styles draw no tree lines on Linux (Fusion, Breeze), so
// MgrTree::drawBranches draws them here, the same under every style: 1-px dotted lines in every other pixel, a vertical line
// through the siblings, a stub to each item, the lines between root items (LINESATROOT), and a 9 x 9 box with - / + on an item
// that has children (HASBUTTONS). The line colour is ours: COLOR_GRAYTEXT's role, made as the mid-grey between the tree's text
// and background colours, so it shows in light and dark themes. The selected item is highlighted on its label only (none of
// the templates has TVS_FULLROWSELECT). Also used by the op dialog's page tree (mccoreres 6544 control 25455, style 0x50910037 =
// HASBUTTONS | HASLINES | LINESATROOT | DISABLEDRAGDROP | SHOWSELALWAYS), without colour settings.
//
// Colours (ours, MGR-COL-1, user request 2026-12-18): Mastercam 2017 has no setting for these windows' colours (the tree takes
// the Windows system colours; System Configuration's Colors page, the Toolpaths manager's Display Options 821 and the registry
// hold none - formats/mcamui_dialogs.md "Manager colours"). Ours: background, text, selected background / text and the lines of
// each manager tree, kept in <config dir>/managers.conf ("toolpaths.background=#rrggbb"); an unset value = today's look (the
// theme's palette). Test runs (MCAMUI_SCRIPT / MCAMUI_EVENTS / --shot) neither read nor write the file unless
// MCAMUI_KEEP_SETTINGS=1, as startup.conf.
#pragma once
#include <QTreeWidget>
#include <QColor>

class MgrTree : public QTreeWidget {
    Q_OBJECT
public:
    enum { TVS_HASBUTTONS = 0x1, TVS_HASLINES = 0x2, TVS_LINESATROOT = 0x4 };
    // TVSTYLE: the template's TVS_* bits; WHICH: MgrColours's manager index (MgrColours::Toolpaths / Solids), -1 = no colour
    // settings (the op dialog's page tree: the lines / buttons / label selection only)
    MgrTree(unsigned tvStyle, int which, QWidget *parent = nullptr);
    ~MgrTree() override;
    int which() const { return which_; }
    void applyColours();                              // the palette from MgrColours (an unset role: the application's)
    QColor lineColour() const;                        // the lines' / buttons' colour now in use
protected:
    void drawBranches(QPainter *p, const QRect &rect, const QModelIndex &index) const override;
    // the selection on the item's text only (the Windows tree without TVS_FULLROWSELECT): the row is drawn with a clear
    // highlight, and the item delegate (LabelSelDelegate in mgrtree.cpp) fills the label's own rectangle
    void drawRow(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
private:
    unsigned tvs_; int which_;
};

namespace MgrColours {
enum { Toolpaths = 0, Solids = 1, NMGR = 2 };
enum { Background = 0, Text, SelBackground, SelText, Lines, NROLE = 5 };
const char *mgrKey(int mgr);                          // "toolpaths" / "solids" (managers.conf keys)
const char *roleKey(int role);                        // "background" / "text" / "selected" / "selectedtext" / "lines"
const char *mgrLabel(int mgr);
const char *roleLabel(int role);
void init(bool testRun);                              // main(): read managers.conf (not in a test run without MCAMUI_KEEP_SETTINGS)
QColor get(int mgr, int role);                        // invalid = not set (the theme's colour)
void set(int mgr, int role, const QColor &c);         // invalid = back to the default; the trees follow at once
bool save();                                          // managers.conf written (not in a test run without MCAMUI_KEEP_SETTINGS)
void dump();                                          // tests: each tree's colours as drawn, and the stored values
bool openDialog(QWidget *parent, bool modal = true);  // the "Manager Colors (ours)" dialog; OK = set + save
QWidget *dialog();                                    // tests: the open dialog (nullptr = none)
}
