// managers - the left dock's manager tabs (viewer/mcamui.c draw_manager): Toolpaths (opmanres toolbars 800 / 804 +
// the operations tree, texts from viewer/optree_text.inc), Solids, Planes, Levels (viewer/levels_ui.inc),
// Recent Functions (MCCore.UI RecentFunctionsManagerView). Read-only in phase 1.
#pragma once
#include <QWidget>
#include <QStringList>
#include <functional>

class QTreeWidget; class QTreeWidgetItem; class QTableWidget; class QVBoxLayout; class QToolBar; class QMenu;
struct UiLayout;

struct CommandSink {
    std::function<bool(const QString &)> ok;     // a ported command (mcamui run_local_x probe)
    std::function<void(const QString &)> run;    // invoke it (by label)
};

class ToolpathsManager : public QWidget {
    Q_OBJECT
public:
    ToolpathsManager(const UiLayout &ui, CommandSink sink, QWidget *parent = nullptr);
    void refresh();
    void updateEnabled();
    int selected() const;
    void setOpExpanded(int op, bool on);
    void expandAll(bool on);                           // the menu's Expand (machine / toolpath group / every op) / Collapse (the ops)
    QMenu *popupMenu(const QPoint &global);            // the right-click menu (OPMANRES menu 780: core_ui cm_items)
    bool setGroupOf(QTreeWidgetItem *it);              // cm_group / cm_gid / cm_mgid from a tree row (the right-click's rule)
    bool currentIsGroup();                             // OnDeleteKey's groupHit: the current row is a group (sets cm_group ..)
    bool focusRow(const QString &text);                 // tests: the tree row with this text made current, the keyboard focus in the tree
    std::function<bool(int act)> menuHas;              // the front end has this menu action
    void beginRename(int group);                       // 3585 Rename: TVM_EDITLABEL on the group's item (core_ui ask: 2 machine, 1 toolpath group)
    void beginOpRename(int op);                        // an op's label edit (TVS_EDITLABELS; core_ui op_rename_begin): the edit on its row, its comment
    class QLineEdit *labelEditor() const;              // tests: the open label edit of the tree, nullptr = none
    void slowClick(int op);
    void slowClickGroup(int group);                    // the slow click on a group row: its label edit (core_ui grp_rename_begin; 2 machine, 1 toolpath group)                            // the click on the label of the selected op: its label edit (core_ui op_rename_begin)
    bool clickPropsRow(int page);                      // tests (ours): a click on the Properties child of that page (itemClicked)
    bool triggerTool(const QString &tip);              // tests (ours): the toolbar button with this tooltip (prefix), as a click
    void expandRow(const QString &row);                // tests (ours)
    bool rowCentre(const QString &row, QPoint *at) const;   // tests (ours): the centre of row oN / gN / mN / oN.K (its K-th child) on the window
    void dumpOps() const;                              // tests (ours): each op row's image index, its toolpath row text and its own text
signals:
    void renamed();                                    // the label edit ended (core_ui ask_end)
    void renameBegun();                                // an op's label edit started in the model (core_ui op_rename_begin): show its editor
    void selectionChanged();
    void paramsRow(int op);                            // the Parameters row / a double click: the op dialog (core_ui open_op_params)
    void toolRow(int op);
    void geomRow(int op);                              // the geometry row: EditSelectedGeometry (a drill op: the Drill Point Manager)                              // the tool row: the Tool Manager on that tool (mcamui draw_manager, phase 7)
    void propsRow(int page, int group);                // a Properties child: Machine Group Properties at that page (core_ui mg_edit_group:
                                                       // GROUP = another machine group's id, 0 the active one)
    void menuRun(int item);                            // a menu item (core_ui cm_run)
    void dropRun(int code);                            // a drag's drop (core_ui opdrag_drop)
protected:
    bool eventFilter(QObject *o, QEvent *e) override;  // the tree's drags (core_ui cui_opdrag.c)
private:
    void fillOp(QTreeWidgetItem *it, int i);
    void contextMenuAt(const QPoint &pt);
    void dragMove(const QPoint &pt); void dragDrop(const QPoint &global); void dragEnd();
    Qt::MouseButton pressBtn_ = Qt::NoButton; QPoint pressPos_; QTreeWidgetItem *pressItem_ = nullptr, *dropItem_ = nullptr; bool dragging_ = false; class QLabel *dragImage_ = nullptr;
    QTreeWidget *tree_; QList<QToolBar *> bars_; CommandSink sink_;
    QList<QPair<class QAction *, QString>> acts_;
    bool filling_ = false;
    bool onLabel(QTreeWidgetItem *it) const;           // the cursor is on the item's text (TVHT_ONITEMLABEL)
    class QTimer *editTimer_ = nullptr; int editOp_ = -999, prevClick_ = -999;   // the click on the selected op's label: the edit after the double-click time
};

// the Solids manager (mastercam.dll HistDlg tree; core_ui cui_extrude.c model: rows, images, sm_menu, sm_menu_act)
class SolidsManager : public QWidget {
    Q_OBJECT
public:
    explicit SolidsManager(QWidget *p = nullptr);
    void refresh();
    QMenu *popupMenu(int rowKind, int rowFeat, const QPoint &global);   // the right-click menu (tests: smpopup)
    void dumpRowPos(QWidget *top) const;              // tests (smrowpos): each visible row's kind, index, text and centre in TOP's pixels
    std::function<void(const std::function<void()> &)> withGL;          // run with the view's GL context (bodies upload)
signals:
    void acted();                                      // a menu action ran (the main window refreshes)
private:
    QTreeWidget *tree_; bool filling_ = false;
};
class PlanesManager : public QWidget { Q_OBJECT public: explicit PlanesManager(QWidget *p = nullptr); void refresh(); protected: void resizeEvent(QResizeEvent *) override; private: QTableWidget *tab_; };
class QLineEdit; class QRadioButton;
class LevelsManager : public QWidget {
    Q_OBJECT
public:
    explicit LevelsManager(QWidget *p = nullptr); void refresh();
    bool testSet(const QString &key, const QString &v);   // tests (lmgrset): num=N / name=TEXT / radio=K / click=ROW,COL
    void dump() const;                                   // tests (lmgr): the rows and the form
signals: void levelsChanged();
protected: void resizeEvent(QResizeEvent *) override;
private:
    void commitNumber(); void nameEdited(const QString &t);
    QTableWidget *tab_; QLineEdit *num_ = nullptr, *name_ = nullptr, *set_ = nullptr, *lo_ = nullptr, *hi_ = nullptr; QRadioButton *radio_[4] = {};
    bool filling_ = false;
};
class RecentManager : public QWidget {
    Q_OBJECT
public:
    RecentManager(CommandSink sink, QWidget *p = nullptr);
    void refresh(const QStringList &recent);
private:
    QVBoxLayout *box_; CommandSink sink_;
};
