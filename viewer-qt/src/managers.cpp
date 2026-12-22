#include <QPainter>
#include "retire.h"
#include "managers.h"
#include "mgrtree.h"
#include "icons.h"
#include "uilayout.h"
#include "core_bridge.h"
#include "core_ui/core_ui.h"
#include "cp1252.h"
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QHash>
#include <QHeaderView>
#include <algorithm>
#include <QTimer>
#include <QMouseEvent>
#include <functional>
#include <QStyle>
#include <QCursor>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QToolBar>
#include <QToolButton>
#include <QLabel>
#include <QLineEdit>
#include <QAbstractItemDelegate>
#include <QRadioButton>
#include <QGridLayout>
#include <QScrollArea>
#include <QAction>
#include <QMenu>
#include <QScrollBar>
#include <QApplication>
extern "C" {
#include "scene.h"
}

static QIcon tvIcon(int n) { return Icons::icon(QString("#file:OPMANRES_TREE_%1.png").arg(n)); }
enum { ROLE_OP = Qt::UserRole + 1, ROLE_KEY = Qt::UserRole + 3, ROLE_GRP = Qt::UserRole + 4, ROLE_GEOM = Qt::UserRole + 5, ROLE_IMG = Qt::UserRole + 6 };   // IMG: an op row's image (tests)   // GEOM: the geometry row   // GRP: the machine group id of -30..-33 rows   // op index, -1 toolpath group, -2 other rows; -30.. a machine group
                                                                      // that is not the active one (machine_group.md 6 / 7): -30 its row, -31 its
                                                                      // Properties, -33 a Properties page, -32 its toolpath group. KEY: the
                                                                      // row's expansion key (refresh keeps it)
/* the item with role R anywhere in the tree (-2: the active machine group's row, a top-level one) */
static QTreeWidgetItem *findRole(QTreeWidget *t, int r) {
    for (QTreeWidgetItemIterator it(t); *it; ++it) if ((*it)->data(0, ROLE_OP).toInt() == r && (r != -2 || !(*it)->parent())) return *it;
    return nullptr;
}

/* ------------------------------------------------------------------------------------------------ Toolpaths */
ToolpathsManager::ToolpathsManager(const UiLayout &ui, CommandSink sink, QWidget *parent) : QWidget(parent), sink_(sink) {
    auto *v = new QVBoxLayout(this); v->setContentsMargins(2, 2, 2, 2); v->setSpacing(1);
    for (int tb = 800; tb <= 804; tb += 4) {           /* the two Toolpaths manager toolbars */
        auto *bar = new QToolBar(this); bar->setIconSize(QSize(16, 16)); bar->setMovable(false);
        int img = 0;                                   /* PNG <tb> strip: one 16 px image per button, in order */
        for (const UiTbBtn &b : ui.tbtns) {
            if (b.tb != tb) continue;
            QString strip = QString("#strip:OPMANRES_PNG_%1.png:%2").arg(tb).arg(img++);
            QAction *a = bar->addAction(Icons::icon(Icons::hasImage(strip) ? strip : b.tip), b.tip);   /* no pack: the tooltip names the fallback icon (ours) */
            a->setToolTip(b.tip);
            QString tip = b.tip;
            connect(a, &QAction::triggered, this, [this, tip] { sink_.run(tip); });
            acts_.append(qMakePair(a, tip));
        }
        v->addWidget(bar); bars_ << bar;
    }
    /* opmanres dialog 145 control 197, style 0x5091082f: TVS_HASBUTTONS | HASLINES | LINESATROOT | EDITLABELS | SHOWSELALWAYS |
       INFOTIP; the lines and buttons drawn by MgrTree (mgrtree.h), the colours ours (MGR-COL-1) */
    tree_ = new MgrTree(MgrTree::TVS_HASBUTTONS | MgrTree::TVS_HASLINES | MgrTree::TVS_LINESATROOT, MgrColours::Toolpaths, this);
    tree_->setHeaderHidden(true); tree_->setIndentation(16);
    tree_->setIconSize(QSize(16, 16)); tree_->setUniformRowHeights(true);
    tree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);   /* the rows show core_ui's op multi-selection (refresh) */
    v->addWidget(tree_, 1);
    connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *it, int) {
        if (filling_ || !it) return;
        int op = it->data(0, ROLE_OP).toInt();
        /* everything this handler needs from the row, read now: geomRow / mg_arrow_after_op / refresh() can rebuild the tree and
           delete `it` (a click on a row under an op after a solid feature was added crashed here, use after free) */
        QTreeWidgetItem *par = it->parent();
        const bool hasPar = par != nullptr;
        const int parOp = hasPar ? par->data(0, ROLE_OP).toInt() : -1;
        const int parIdx = hasPar ? par->indexOfChild(it) : 0;
        const int grp = it->data(0, ROLE_GRP).toInt();
        const bool geom = it->data(0, ROLE_GEOM).toInt() != 0;
        const bool lbl = onLabel(it);
        it = nullptr; par = nullptr;
        /* the Toolpaths tree has TVS_EDITLABELS (opmanres dialog 145, control 197, style 0x5091082f): a click on the LABEL of the item
           that is already the selected one (the tree's caret) starts its label edit after the double-click time, unless a double click
           comes first (the Windows tree control's rule, TVHT_ONITEMLABEL); OnBeginlabeledit @1803609f0 refuses it with Ctrl / Shift
           held, takes ops (lParam = op id > 0: the comment) and groups (lParam -1: the group's name, then OnEndlabeledit's group rules) */
        Qt::KeyboardModifiers km = QApplication::keyboardModifiers();
        bool ctrl = (km & Qt::ControlModifier) != 0, shift = (km & Qt::ShiftModifier) != 0;
        /* another machine group's rows (formats/machine_group.md 7, COpMgrTree::Selchanged): a Properties page opens THAT group's sheet
           (EditGroup with the row's group id) without moving the insert arrow; its row, Properties and toolpath group rows only select
           (SelectGroup: NOT PORTED for another group) */
        if (op == -33) { emit propsRow(parIdx, grp); return; }
        if (op <= -30) return;
        /* a row under an op (Parameters, tool, geometry, toolpath): MoveInsertItem(op) - the arrow after the op, its machine group the
           active one (core_ui mg_arrow_after_op); the op row itself does not move it */
        if ((op == -3 || op == -4 || op == -2) && hasPar && parOp >= 0) {
            /* the geometry row: Selchanged case -5 -> EditSelectedGeometry (opman_tree_all.c l.42221 / l.15851): a drill op's Drill Point Manager */
            if (geom) emit geomRow(parOp);
            CuiMgRow rows[2]; if (cui_mg_rows(rows, 2)) { mg_arrow_after_op(parOp); if (op == -2) { refresh(); emit selectionChanged(); return; } }
        }
        int key = op >= 0 ? op : op == -1 ? -1 : !hasPar ? -100 : -999;   /* -100: the machine group row */
        bool slow = !ctrl && !shift && key != -999 && (op >= 0 ? sel == op : key == prevClick_) && lbl;
        prevClick_ = key;
        if (slow) { editOp_ = key; editTimer_->start(QApplication::doubleClickInterval()); }
        if (key == -100) return;
        if (op == -1) { sel = -1; msel_owner = -9; }    /* the toolpath group row: every operation (sel < 0) */
        else if (op >= 0) op_click(op, ctrl, shift);    /* COpMgrTree::Selchanged: Ctrl toggles, Shift a range (core_ui op_click) */
        else if (op == -3) { int o = parOp;   /* the Parameters row: sel, then the op dialog (mcamui) */
            if (o >= 0) { sel = o; msel_owner = -9; sim = -1; refresh(); emit selectionChanged(); emit paramsRow(o); } return; }
        else if (op == -4) { int o = parOp; if (o >= 0) emit toolRow(o); refresh(); return; }   /* the tool row (mcamui: show_tm, tm_part_sel) */
        else if (op <= -10 && op >= -12) { emit propsRow(-10 - op, 0); return; }   /* COpMgrTree::Selchanged -0x10..-0x12 -> EditGroup(page 0..2) (core_ui st_open) */
        else return;
        sim = -1;
        refresh(); emit selectionChanged();
    });
    editTimer_ = new QTimer(this); editTimer_->setSingleShot(true);
    connect(editTimer_, &QTimer::timeout, this, [this] {
        if (!ask.act) { if (editOp_ >= 0 && sel == editOp_) slowClick(editOp_); else if (editOp_ == -1 || editOp_ == -100) slowClickGroup(editOp_ == -100 ? 2 : 1); }
        editOp_ = -999; });
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it, int) {   /* a double click on an op row: its parameters (mcamui) */
        editTimer_->stop(); editOp_ = -999;             /* no label edit (the Windows tree control: a double click is not a slow click) */
        if (!it && (qEnvironmentVariableIsSet("MCAMUI_FUZZ") || qEnvironmentVariableIsSet("MCAMUI_FUZZ_REPLAY"))) fprintf(stderr, "    (F13: a double click with no item)\n");   /* tests: the case's check */
        if (filling_ || !it) return;                   /* FUZZ-F13: QTreeView emits doubleClicked for an invalid index (a double click right of a row's
                                                          text, a row at that height but no item under the point): itemFromIndex = NULL */
        int op = it->data(0, ROLE_OP).toInt(); if (op >= 0) emit paramsRow(op);
    });
    /* the right-click (mcamui draw_manager): an op row selects the operation first (a selected one keeps the set), the
       machine / toolpath group rows set the group the Groups items act on (cm_group 2 / 1), Ctrl held shows Solid Drill */
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tree_, &QTreeWidget::customContextMenuRequested, this, &ToolpathsManager::contextMenuAt);
    tree_->viewport()->installEventFilter(this);       /* the drags */
    /* the label edit ends (OnEndlabeledit, core_ui ask_end): Enter / the focus leaving = the text, Esc = no change */
    connect(tree_->itemDelegate(), &QAbstractItemDelegate::closeEditor, this, [this](QWidget *ed, QAbstractItemDelegate::EndEditHint hint) {
        if (!ask.act) return;
        auto *le = qobject_cast<QLineEdit *>(ed);
        if (hint == QAbstractItemDelegate::RevertModelCache || !le) ask_end(0);
        else { snprintf(ask.v[0], sizeof ask.v[0], "%s", ((ask.act == CM_GRP_RENAME && cm_group == 2) || ask.act == CM_OP_RENAME ? Cp1252::fromQ(le->text()) : le->text().toUtf8()).constData()); ask_end(1); }   /* the machine group and an op comment: ANSI */
        emit renamed();
    });
    updateEnabled();
}
/* the right-click menu at PT (the tree's viewport) */
void ToolpathsManager::contextMenuAt(const QPoint &pt) {
    QTreeWidgetItem *it = tree_->itemAt(pt); int op = it ? it->data(0, ROLE_OP).toInt() : -9;
    setGroupOf(it);
    if (it && op >= 0) { if (op_selected(op)) msel_owner = op; else msel_owner = -9; sel = op; sim = -1; refresh(); emit selectionChanged(); }
    cm_ctrl = (QApplication::keyboardModifiers() & Qt::ControlModifier) != 0;
    popupMenu(tree_->viewport()->mapToGlobal(pt));
}
/* ---- the drags: operations and groups with the left or the right button (core_ui cui_opdrag.c has the rules and the drop; formats/opmanager_menu.md
   "Drag and drop"). The tree control starts a drag when the mouse leaves the press by the system's drag distance (TVN_BEGINDRAG / TVN_BEGINRDRAG;
   ours: QApplication::startDragDistance); then every move looks for a row that takes the drop (COpMgrTree::OnMouseMove @1803619c0) and the
   button's release drops (OnLButtonUp @1803618a0 = OnRButtonUp). A right press opens its menu on the release, when it was no drag (NM_RCLICK) */
static bool dragRow(QTreeWidgetItem *it, int *kind, int *op, int *gid) {
    int r = it ? it->data(0, ROLE_OP).toInt() : -9; *op = -1; *gid = 0;
    if (r >= 0) { *kind = OPDRAG_OP; *op = r; return true; }
    if (r == -1 || r == -32) *kind = OPDRAG_TPG;
    else if (it && !it->parent() && (r == -2 || r == -30)) *kind = OPDRAG_MACH;
    else return false;
    *gid = it->data(0, ROLE_GRP).toInt();
    return true;
}
bool ToolpathsManager::eventFilter(QObject *o, QEvent *e) {
    if (o != tree_->viewport()) return QWidget::eventFilter(o, e);
    auto *m = static_cast<QMouseEvent *>(e);
    switch (e->type()) {
    case QEvent::ContextMenu:                          /* X11 / Wayland send it with the press: the release opens the menu */
        return static_cast<QContextMenuEvent *>(e)->reason() == QContextMenuEvent::Mouse;
    case QEvent::MouseButtonPress:
        if (dragging_) return true;
        if (m->button() != Qt::LeftButton && m->button() != Qt::RightButton) break;
        pressBtn_ = m->button(); pressPos_ = m->position().toPoint(); pressItem_ = tree_->itemAt(pressPos_);
        if (pressBtn_ == Qt::RightButton) { tree_->setFocus(Qt::MouseFocusReason); return true; }
        break;
    case QEvent::MouseMove: {
        if (dragging_) { dragMove(m->position().toPoint()); return true; }
        if (pressBtn_ == Qt::NoButton || !(m->buttons() & pressBtn_) || !pressItem_) break;
        int kind, op, gid;
        if ((m->position().toPoint() - pressPos_).manhattanLength() >= QApplication::startDragDistance() && !ask.act && dragRow(pressItem_, &kind, &op, &gid)
            && opdrag_begin(kind, op, gid, pressBtn_ == Qt::RightButton)) {
            editTimer_->stop(); editOp_ = -999;
            dragging_ = true;
            /* the drag image (OnBegindrag l.19737..): the row's image and text, several operations image 0x12; no mouse cursor */
            QTreeWidgetItem *src = opdrag_item() >= 0 ? findRole(tree_, opdrag_item()) : pressItem_; if (!src) src = pressItem_;
            if (!dragImage_) { dragImage_ = new QLabel(tree_->viewport()); dragImage_->setAttribute(Qt::WA_TransparentForMouseEvents); }
            QIcon ic = opdrag_count() > 1 ? tvIcon(18) : src->icon(0); QString t = opdrag_count() > 1 ? QString() : src->text(0);
            QFontMetrics fm(tree_->font()); int h = qMax(16, fm.height());
            QPixmap pm(18 + fm.horizontalAdvance(t) + 2, h); pm.fill(Qt::transparent);
            { QPainter p(&pm); p.setOpacity(0.6); p.drawPixmap(0, (h - 16) / 2, ic.pixmap(16, 16)); p.setFont(tree_->font()); p.setPen(tree_->palette().color(QPalette::Text)); p.drawText(QRect(18, 0, pm.width() - 18, h), Qt::AlignVCenter, t); }
            dragImage_->setPixmap(pm); dragImage_->resize(pm.size());
            tree_->viewport()->setCursor(Qt::BlankCursor);
            dragMove(m->position().toPoint());
        }
        return true;                                   /* (no rubber-band selection: the tree control has none) */
    }
    case QEvent::MouseButtonRelease: {
        if (dragging_) { if (m->button() == pressBtn_) { pressBtn_ = Qt::NoButton; dragDrop(m->globalPosition().toPoint()); } return true; }
        bool menu = m->button() == Qt::RightButton && pressBtn_ == Qt::RightButton; QPoint pt = m->position().toPoint();
        pressBtn_ = Qt::NoButton; pressItem_ = nullptr;
        if (menu) { contextMenuAt(pt); return true; }
        break;
    }
    default: break;
    }
    return QWidget::eventFilter(o, e);
}
void ToolpathsManager::dragMove(const QPoint &pt) {
    QWidget *vp = tree_->viewport(); QTreeWidgetItem *it = vp->rect().contains(pt) ? tree_->itemAt(pt) : nullptr;
    int kind, op, gid;
    if (it) {                                          /* a row that takes the drop: highlighted (TVGN_DROPHILITE); over another one the last stays */
        if (it != dropItem_ && dragRow(it, &kind, &op, &gid) && opdrag_over(kind, op, gid)) {
            auto paint = [&](QTreeWidgetItem *w, bool on) { filling_ = true; w->setBackground(0, on ? QBrush(tree_->palette().color(QPalette::Highlight)) : QBrush()); w->setForeground(0, on ? QBrush(tree_->palette().color(QPalette::HighlightedText)) : QBrush()); filling_ = false; };
            if (dropItem_) paint(dropItem_, false);
            paint(dropItem_ = it, true);
        }
    } else {                                           /* outside the tree: it scrolls (l.20594-20671) - 3 steps sideways, the row before the first / after the last shown */
        QScrollBar *h = tree_->horizontalScrollBar();
        if (pt.x() >= vp->width()) h->setValue(h->value() + 3 * h->singleStep());
        else if (pt.x() < 0) h->setValue(h->value() - 3 * h->singleStep());
        if (pt.y() < 0) { if (QTreeWidgetItem *f = tree_->itemAt(1, 1)) if (QTreeWidgetItem *a = tree_->itemAbove(f)) tree_->scrollToItem(a, QAbstractItemView::EnsureVisible); }
        else if (pt.y() >= vp->height()) { if (QTreeWidgetItem *l = tree_->itemAt(1, vp->height() - 1)) { QTreeWidgetItem *b = tree_->itemBelow(l); tree_->scrollToItem(b ? b : l, QAbstractItemView::EnsureVisible); } }
    }
    dragImage_->move(pt + QPoint(8, 4)); dragImage_->show(); dragImage_->raise();
}
void ToolpathsManager::dragDrop(const QPoint &global) {
    if (dragImage_) dragImage_->hide();
    tree_->viewport()->unsetCursor();
    int code = opdrag_release();
    if (!code) { dragEnd(); return; }
    if (code != OPDRAG_MENU) { emit dropRun(code); dragEnd(); return; }
    OpDragItem it[8]; int n = opdrag_menu(it);
    QMenu *mu = new QMenu(this); mu->setObjectName("opDragMenu"); mu->setAttribute(Qt::WA_DeleteOnClose);
    for (int k = 0; k < n; k++) {
        if (!it[k].code && !it[k].text[0]) { mu->addSeparator(); continue; }
        QAction *a = mu->addAction(QString::fromLatin1(it[k].text)); a->setEnabled(it[k].on != 0);
        int c = it[k].code; connect(a, &QAction::triggered, this, [this, c] { emit dropRun(c); dragEnd(); });
    }
    connect(mu, &QMenu::aboutToHide, this, [this] { QTimer::singleShot(0, this, [this] { if (dragging_) dragEnd(); }); });   /* closed without an answer: code 0 (the hide comes before an item's triggered) */
    mu->popup(global);
}
void ToolpathsManager::dragEnd() { dragging_ = false; pressItem_ = dropItem_ = nullptr; opdrag_end(); refresh(); emit selectionChanged(); }
void ToolpathsManager::expandRow(const QString &row) { QPoint q; if (rowCentre(row, &q)) if (QTreeWidgetItem *it = tree_->itemAt(tree_->viewport()->mapFrom(window(), q))) it->setExpanded(true); }
bool ToolpathsManager::rowCentre(const QString &row, QPoint *at) const {
    int k = row.mid(1).section('.', 0, 0).toInt(), sub = row.section('.', 1, 1).toInt(), n = 0;
    for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
        int kind, op, gid; if (!dragRow(*it, &kind, &op, &gid)) continue;
        if (kind != (row[0] == 'o' ? OPDRAG_OP : row[0] == 'g' ? OPDRAG_TPG : OPDRAG_MACH) || ++n != k) continue;
        QTreeWidgetItem *w = sub ? (*it)->child(sub - 1) : *it; if (!w) return false;
        QRect r = tree_->visualItemRect(w); if (r.isEmpty()) return false;
        *at = tree_->viewport()->mapTo(window(), QPoint(qMin(r.left() + 30, tree_->viewport()->width() - 2), r.center().y())); return true;
    }
    return false;
}
/* 3585 Rename = TVM_EDITLABEL on the clicked group (formats/opmanager_menu.md; mcamui tree_rename_row) */
void ToolpathsManager::beginRename(int group) {
    QTreeWidgetItem *it = findRole(tree_, group == 2 ? -2 : -1);   /* the active machine group's row / its toolpath group */
    if (!it) return;
    filling_ = true; it->setFlags(it->flags() | Qt::ItemIsEditable); it->setText(0, cm_group == 2 ? Cp1252::toQ(ask.v[0]) : QString::fromUtf8(ask.v[0])); filling_ = false;
    tree_->setFocus(); tree_->editItem(it, 0);
}
/* an op's label edit (core_ui op_rename_begin = OnBeginlabeledit: the edit holds the op's comment, not the row text); its end is
   the closeEditor handler above (OnEndlabeledit: core_ui ask_end -> op_set_comment), then the row is rebuilt (renamed -> refresh) */
void ToolpathsManager::beginOpRename(int op) {
    if (op < 0) return;
    QTreeWidgetItem *it = findRole(tree_, op);
    if (!it) return;
    filling_ = true; it->setFlags(it->flags() | Qt::ItemIsEditable); it->setText(0, Cp1252::toQ(ask.v[0])); filling_ = false;
    tree_->setFocus(); tree_->editItem(it, 0);
}
QLineEdit *ToolpathsManager::labelEditor() const {
    for (QLineEdit *le : tree_->findChildren<QLineEdit *>()) if (le->isVisible()) return le;
    return nullptr;
}
/* the slow click on a group row: OnBeginlabeledit lParam -1 (the item's text, this +0x3e88), the rename of 3585 from there on
   (core_ui grp_rename_begin / ask_ok: OnEndlabeledit's group rules); GROUP = 2 the machine group, 1 the toolpath group */
void ToolpathsManager::slowClickGroup(int group) { cm_group = group; cm_mgid = 0; grp_rename_begin(); emit renameBegun(); }
/* TVHT_ONITEMLABEL: the point on the item's text, not its icon or the space after it. The text's rectangle as the item view lays
   it out (ours: QCommonStyle's item layout - icon, then the text with the focus-frame margins) */
bool ToolpathsManager::onLabel(QTreeWidgetItem *it) const {
    QPoint pt = tree_->viewport()->mapFromGlobal(QCursor::pos());
    QRect r = tree_->visualItemRect(it); int m = tree_->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, tree_) + 1;
    int x0 = r.left() + (it->icon(0).isNull() ? 0 : tree_->iconSize().width() + 2 * m), x1 = x0 + tree_->fontMetrics().horizontalAdvance(it->text(0)) + 2 * m;
    return pt.x() >= x0 && pt.x() <= x1 && pt.y() >= r.top() && pt.y() <= r.bottom();
}
void ToolpathsManager::slowClick(int op) { if (op_rename_begin(op)) emit renameBegun(); }
void ToolpathsManager::expandAll(bool on) {
    /* CM_EXPAND: mach_open = grp_open = 1, every op open; CM_COLLAPSE: the ops (every machine group's) */
    for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
        int r = (*it)->data(0, ROLE_OP).toInt();
        if (r >= 0) (*it)->setExpanded(on);
        else if (on && (r == -1 || r == -32 || r == -30 || (r == -2 && !(*it)->parent()))) (*it)->setExpanded(true);
    }
}
/* OPMANRES menu 780 as core_ui's cm_items (cascade by depth, CM_ALIAS shows another item's children, CM_HIDE / CM_CTRL
   rules, cm_usable): leaves run core_ui cm_run; items whose dialog this front end does not have yet are greyed */
/* the group a tree row stands for (cm_group / cm_gid / cm_mgid, as the right-click sets them; 0 for an op, a Properties row or none):
   the rows whose lParam is -1 in COpMgrTree (InitTvItem: machine and toolpath groups) */
bool ToolpathsManager::setGroupOf(QTreeWidgetItem *it) {
    int op = it ? it->data(0, ROLE_OP).toInt() : -9;
    cm_group = 0; cm_mgid = 0; cm_gid = 0;
    if (it && op == -1) { cm_group = 1; cm_gid = it->data(0, ROLE_GRP).toInt(); }   /* the arrow's toolpath group (its id when the tree lists every group) */
    else if (it && op == -30) { cm_group = 2; cm_mgid = it->data(0, ROLE_GRP).toInt(); }   /* another machine group: Groups > Rename / Delete act on it (OnRclick 0xe01 / 0xe02) */
    else if (it && op == -32) { cm_group = 3; cm_gid = it->data(0, ROLE_GRP).toInt(); }   /* another machine group's toolpath group: Groups > Delete (0xe02; its Rename NOT PORTED) */
    else if (it && op <= -30) cm_group = 0;         /* another group's Properties rows: not group items (OnRclick greys the Groups items) */
    else if (it && op == -2 && !it->parent()) cm_group = 2;   /* the active machine group (its Properties rows are -2 too, with a parent) */
    return cm_group != 0;
}
/* OnDeleteKey step 3 (formats/align_ops.md 1.2): groupHit = the tree's current item is a group */
bool ToolpathsManager::currentIsGroup() { return setGroupOf(tree_->currentItem()); }
bool ToolpathsManager::focusRow(const QString &text) {   /* a mouse click on the row: current item + itemClicked (its selection rules), the focus */
    auto find = [&]() -> QTreeWidgetItem * { for (QTreeWidgetItemIterator it(tree_); *it; ++it) if ((*it)->text(0) == text) return *it; return nullptr; };
    QTreeWidgetItem *it = find(); if (!it) return false;
    tree_->setCurrentItem(it); emit tree_->itemClicked(it, 0);
    if (!(it = find())) return false;                  /* (the click may rebuild the rows) */
    tree_->setCurrentItem(it, 0, QItemSelectionModel::NoUpdate); tree_->setFocus(Qt::OtherFocusReason); editTimer_->stop(); editOp_ = -999;
    return true;
}
QMenu *ToolpathsManager::popupMenu(const QPoint &global) {
    if (!cm_menu_shown()) return nullptr;              /* OnRclick: the Design product without a group shows no menu (core_ui cui_ops.c) */
    std::function<bool(int)> qtUsable = [&](int i) -> bool {
        const CMItem &m = cm_items[i];
        if (m.act == CM_SEP) return false;
        if (m.act == CM_MILLPOP && cm_router()) return false;
        if (m.act == CM_ALIAS && !cm_router()) return false;
        if (!cm_has_kids(i)) return cm_leaf_ok(m.act) && (!menuHas || menuHas(m.act));
        int t = cm_kids_of(i);
        for (int k = t + 1; k < CM_N && cm_items[k].depth > cm_items[t].depth; k++)
            if (cm_shown(k) && !cm_has_kids(k) && cm_leaf_ok(cm_items[k].act) && (!menuHas || menuHas(cm_items[k].act))) return true;
        return false;
    };
    std::function<void(QMenu *, int, int)> fill = [&](QMenu *mu, int parent, int depth) {
        for (int i = parent + 1; i < CM_N && cm_items[i].depth >= depth; i++) {
            if (cm_items[i].depth != depth || !cm_shown(i)) continue;
            if (cm_items[i].act == CM_SEP) { mu->addSeparator(); continue; }
            QString t = QString::fromUtf8(cm_items[i].text).replace('&', "&&");
            if (cm_has_kids(i)) { QMenu *sm = mu->addMenu(t); sm->setEnabled(qtUsable(i)); fill(sm, cm_kids_of(i), cm_items[cm_kids_of(i)].depth + 1); }
            else { QAction *a = mu->addAction(t); bool ok = qtUsable(i); a->setEnabled(ok); if (ok) connect(a, &QAction::triggered, this, [this, i] { emit menuRun(i); }); }
        }
    };
    QMenu *m = new QMenu(this); m->setAttribute(Qt::WA_DeleteOnClose);
    fill(m, -1, 0);
    m->popup(global);
    return m;
}

void ToolpathsManager::updateEnabled() { for (auto &a : acts_) a.first->setEnabled(sink_.ok(a.second)); }   /* unported: greyed */
int ToolpathsManager::selected() const { return sel; }

void ToolpathsManager::fillOp(QTreeWidgetItem *opIt, int i) {
    char t[256];
    /* row images: COpMgrTree image list (LoadImageList, opmanres bitmaps) indices from InitTvItem -
       Parameters 6, tool 8, toolpath 0xd (0x29 none); geometry / op / group rows NOT DECODED */
    qc_params_row(i, t, sizeof t);          /* item texts: optree_text.inc (InitTvItem -3 .. -6) */
    auto *a = new QTreeWidgetItem(opIt, QStringList(QString::fromUtf8(t))); a->setIcon(0, tvIcon(6)); a->setData(0, ROLE_OP, -3);   /* -3: the Parameters row */
    qc_tool_row(i, t, sizeof t);
    a = new QTreeWidgetItem(opIt, QStringList(QString::fromUtf8(t))); a->setIcon(0, tvIcon(8)); a->setData(0, ROLE_OP, -4);   /* -4: the tool row */
    qc_geom_row(i, t, sizeof t);
    a = new QTreeWidgetItem(opIt, QStringList(QString::fromUtf8(t))); a->setIcon(0, tvIcon(10)); a->setData(0, ROLE_OP, -2); a->setData(0, ROLE_GEOM, 1);   /* -5 geometry: 10 */
    qc_path_row(i, t, sizeof t);
    a = new QTreeWidgetItem(opIt, QStringList(QString::fromUtf8(t))); a->setIcon(0, tvIcon(qc_op_npts(i) ? 13 : 41)); a->setData(0, ROLE_OP, -2);
}

void ToolpathsManager::refresh() {
    filling_ = true;
    pressItem_ = dropItem_ = nullptr;                  /* (the rows are made again) */
    /* the rows' expansion, kept by key (mcamui: mach_open 1, props_open 0, grp_open 1, the ops closed) */
    QHash<QString, bool> was;
    for (QTreeWidgetItemIterator it(tree_); *it; ++it) { QString k = (*it)->data(0, ROLE_KEY).toString(); if (!k.isEmpty()) was.insert(k, (*it)->isExpanded()); }
    auto keep = [&](QTreeWidgetItem *it, const QString &k, bool dflt) { it->setData(0, ROLE_KEY, k); it->setExpanded(was.value(k, dflt)); };
    tree_->clear();
    if (!qc_loaded() || mg_none()) { filling_ = false; return; }   /* core_ui mg_none: no machine group (the Design product) - an empty tree */
    static const char *pk[3] = { "Files", "Tool settings", "Stock setup" };
    QList<QPair<QTreeWidgetItem *, int>> ops;
    auto addOps = [&](QTreeWidgetItem *grp, int gid) {   /* the ops of a toolpath group (gid 0: every op, one machine group) */
        for (int i = 0; i < qc_nops(); i++) {
            if (gid && cui_mg_op_group(i) != gid) continue;
            char t[256]; qc_op_row(i, t, sizeof t);        /* optree_text.inc (InitTvOpText) */
            bool s = op_selected(i) != 0;                   /* the multi-selection (core_ui op_selected) */
            auto *it = new QTreeWidgetItem(grp, QStringList(Cp1252::toQ(t)));   /* the row's comment is ANSI (op +6, cp1252.h); the rest ASCII */
            /* InitTvItem -2 (decomp/opman_tree_all.c l.3663-3729): op 4, selected 5; dirty (op+0x94) 0x13 / selected 0x18; an unselected op with
               op +0xe8 "POSTING OFF" 0x1d (the ghost; dirty wins), a selected one keeps 5 (the selected branch does not read +0xe8) */
            int img = qc_op_stale(i) ? (s ? 24 : 19) : s ? 5 : qc_op_post_off(i) ? 29 : 4;
            it->setIcon(0, tvIcon(img)); it->setData(0, ROLE_IMG, img);
            it->setData(0, ROLE_OP, i);
            fillOp(it, i);
            if (s) it->setSelected(true);
            ops.append(qMakePair(it, i));
        }
    };
    CuiMgRow rows[64]; int nr = cui_mg_rows(rows, 64);
    if (!nr) {   /* one machine group: its row, Properties, the toolpath group with every op */
        auto *mach = new QTreeWidgetItem(tree_, QStringList(Cp1252::toQ(mach_grp_name))   /* the group's ANSI name (cp1252.h) */); mach->setIcon(0, tvIcon(49)); mach->setData(0, ROLE_OP, -2);   /* InitTvItem -1: machine group 0x31 */
        auto *props = new QTreeWidgetItem(mach, QStringList(QString::fromLatin1(grp_props_label()))); props->setIcon(0, tvIcon(51)); props->setData(0, ROLE_OP, -2);   /* -0xf Properties: 0x33 */
        /* Properties children: opmanres 3829 / 3826 / 3827, images 0x34-0x36 (InitTvItem -0x10..-0x12). A mill group has no 4th
           child: -0x13 "Safety zone" (3828) is built only for a wire group with an Agie machine and gated by RunningSafetyZone()
           = false (decomp/opman_tree_all.c l.29239-29262, decomp/mastercam_safetyzone_editgroup.c) */
        for (int k = 0; k < 3; k++) { auto *c = new QTreeWidgetItem(props, QStringList(pk[k])); c->setIcon(0, tvIcon(52 + k)); c->setData(0, ROLE_OP, -10 - k); }   /* -10..-13: page k */
        auto *grp = new QTreeWidgetItem(mach, QStringList(QString::fromUtf8(tp_grp_name))); grp->setIcon(0, tvIcon(16)); grp->setData(0, ROLE_OP, -1);   /* -1 toolpath group: 0x10 */
        if (sel < 0) grp->setSelected(true);
        addOps(grp, 0);
        keep(mach, "m", true); keep(props, "p", false); keep(grp, "g", true);
    } else {
        /* two or more machine groups (formats/machine_group.md 6; COpMgrTree::LoadTree / AddGroup): each root group in the list's order
           with its Properties and its toolpath groups, each op under its own toolpath group. The active group (the insert arrow's) has
           the rows that act (its Properties pages, Rename, the toolpath group row); another group's rows show only (-30..-33) */
        QTreeWidgetItem *mach = nullptr; bool act = false;
        for (int r = 0; r < nr; r++) {
            const CuiMgRow &R = rows[r];
            QString id = QString::number(R.id);
            if (!R.depth) {
                act = R.active;
                mach = new QTreeWidgetItem(tree_, QStringList(Cp1252::toQ(R.name))); mach->setIcon(0, tvIcon(49)); mach->setData(0, ROLE_OP, act ? -2 : -30); mach->setData(0, ROLE_GRP, R.id);
                auto *props = new QTreeWidgetItem(mach, QStringList(QString::fromLatin1(R.props))); props->setIcon(0, tvIcon(51)); props->setData(0, ROLE_OP, act ? -2 : -31); props->setData(0, ROLE_GRP, R.id);
                for (int k = 0; k < 3; k++) { auto *c = new QTreeWidgetItem(props, QStringList(pk[k])); c->setIcon(0, tvIcon(52 + k)); c->setData(0, ROLE_OP, act ? -10 - k : -33); c->setData(0, ROLE_GRP, R.id); }
                keep(mach, "m" + id, true); keep(props, "p" + id, false);
            } else if (mach) {
                auto *grp = new QTreeWidgetItem(mach, QStringList(Cp1252::toQ(R.name))); grp->setIcon(0, tvIcon(16)); grp->setData(0, ROLE_OP, R.active ? -1 : -32); grp->setData(0, ROLE_GRP, R.id);
                if (R.active && sel < 0) grp->setSelected(true);
                addOps(grp, R.id);
                keep(grp, "g" + id, true);
            }
        }
    }
    for (auto &o : ops) keep(o.first, "o" + QString::number(o.second), false);
    filling_ = false;
    updateEnabled();
}

bool ToolpathsManager::clickPropsRow(int page) {   /* tests (ours): the tree row's itemClicked, as a mouse click delivers it */
    for (QTreeWidgetItemIterator it(tree_); *it; ++it)
        if ((*it)->data(0, ROLE_OP).toInt() == -10 - page && (*it)->parent() && (*it)->parent()->data(0, ROLE_OP).toInt() == -2) { emit tree_->itemClicked(*it, 0); return true; }
    return false;
}

bool ToolpathsManager::triggerTool(const QString &tip) {   /* tests (ours) */
    for (auto &a : acts_) if (a.second.startsWith(tip, Qt::CaseInsensitive)) { if (!a.first->isEnabled()) return false; a.first->trigger(); return true; }
    return false;
}
void ToolpathsManager::dumpOps() const {                 /* tests (ours): "op N img K | <toolpath row>" */
    for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
        int op = (*it)->data(0, ROLE_OP).toInt(); if (op < 0 || !(*it)->data(0, ROLE_IMG).isValid()) continue;
        QTreeWidgetItem *path = (*it)->childCount() ? (*it)->child((*it)->childCount() - 1) : nullptr;
        printf("    op %d img %d | %s | %s\n", op + 1, (*it)->data(0, ROLE_IMG).toInt(), path ? path->text(0).toUtf8().constData() : "", (*it)->text(0).toUtf8().constData());
    }
}

void ToolpathsManager::setOpExpanded(int op, bool on) {
    if (op < 0) return;
    if (QTreeWidgetItem *it = findRole(tree_, op)) it->setExpanded(on);
}

/* ------------------------------------------------------------------------------------------------ Solids */
/* the history tree (mastercam.dll HistDlg, ../decomp/mastercam_histdlg.c; the model and its sources: core_ui
   cui_extrude.c "Solids manager model", moved from viewer/solidsmgr_ui.inc). Rows: the part's Parasolid solids (their
   description, else opmanres 27600 "Solid", image 0 of bitmap 749) with their stored history ops and the "Stop Op" row
   (mc_add_solid_to_dialog, core_ui sm_psolid_* / sm_pop_*), then each body made by Extrude
   ("Solid", expandable, open by default) with its features (text = the op name, else opmanres 27601 + type; image
   type * 4 + 8, selected type * 4 + 10). A click selects the row (sm_sel_kind / sm_sel_idx); a right click opens the
   FUN_180230a10 menu (Solids / Model Prep submenus with the ribbon's solid commands, then the row kind's items; unported
   items greyed, as mcamui). No toolbar: mcamui's Solids tab has none (its toolbar is NOT DECODED). */
enum { ROLE_SMK = Qt::UserRole + 2, ROLE_SMI };          /* row kind (1 body, 2 feature, 3 part solid, 4 its op = solid * 1024 + op, 5 its Stop Op), index */
SolidsManager::SolidsManager(QWidget *p) : QWidget(p) {
    auto *v = new QVBoxLayout(this); v->setContentsMargins(2, 2, 2, 2);
    /* opmanres dialog 148 "Solids" control 199 (SolidsMgrBar, IDD 0x94; DDX_Control 0xc7 @180486740), style 0x5091082f: TVS_HASBUTTONS |
       HASLINES | LINESATROOT | EDITLABELS | SHOWSELALWAYS | INFOTIP; lines / buttons by MgrTree, the colours ours (MGR-COL-1) */
    tree_ = new MgrTree(MgrTree::TVS_HASBUTTONS | MgrTree::TVS_HASLINES | MgrTree::TVS_LINESATROOT, MgrColours::Solids, this);
    tree_->setHeaderHidden(true); tree_->setIconSize(QSize(16, 16)); tree_->setIndentation(16);
    tree_->setUniformRowHeights(true); tree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    v->addWidget(tree_);
    connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *it, int) {
        if (filling_ || !it) return;
        sm_sel_kind = it->data(0, ROLE_SMK).toInt(); sm_sel_idx = it->data(0, ROLE_SMI).toInt();
        { int taken = 0; auto fn = [&taken] { taken = mpc_tree_click(sm_sel_kind, sm_sel_idx); }; if (withGL) withGL(fn); else fn();   /* Clear / Set Feature: an op row (core_ui cui_mpcolor.c) */
          if (taken) { QMetaObject::invokeMethod(this, [this] { refresh(); emit acted(); }, Qt::QueuedConnection); return; } }
        refresh();
    });
    auto openFlag = [this](QTreeWidgetItem *it, bool on) {
        int kind = it->data(0, ROLE_SMK).toInt(), b = it->data(0, ROLE_SMI).toInt();
        if (!filling_ && kind == 4 && loaded && (b >> 10) < F.nsolids && (b & 1023) < F.solids[b >> 10].nops) F.solids[b >> 10].ops[b & 1023].f11 = on;   /* an op row with tool solids: kept over the rebuild of the rows */
        if (filling_ || (kind != 1 && kind != 3) || b < 0 || b >= 512) return;
        if (kind == 1) sm_body_open[b] = on; else sm_psolid_open[b] = on;
    };
    /* a double click (core_ui sm_dblclk: mastercam.dll WM_LBUTTONDBLCLK -> FUN_1802304c0 -> FUN_18022d2b0): the tree control's own
       handling first (a row with children expands / collapses: the Windows tree's default), then an editable op row opens Edit
       Parameters. Ours: taken from the viewport's double-click event - QTreeWidget::itemDoubleClicked never comes here, because the
       first click's itemClicked rebuilds the tree (refresh) and the view's pressed index is gone by the double click */
    struct DblFilter : QObject {
        SolidsManager *m; QTreeWidget *t; std::function<void(QTreeWidgetItem *)> f;
        DblFilter(SolidsManager *m_, QTreeWidget *t_, std::function<void(QTreeWidgetItem *)> f_) : QObject(m_), m(m_), t(t_), f(std::move(f_)) {}
        bool eventFilter(QObject *, QEvent *e) override {
            if (e->type() != QEvent::MouseButtonDblClick) return false;
            auto *me = static_cast<QMouseEvent *>(e); if (me->button() != Qt::LeftButton) return false;
            QTreeWidgetItem *it = t->itemAt(me->position().toPoint()); if (!it) return false;
            if (it->childCount()) it->setExpanded(!it->isExpanded());
            f(it); return true;
        }
    };
    tree_->viewport()->installEventFilter(new DblFilter(this, tree_, [this](QTreeWidgetItem *it) {
        if (filling_ || !it) return;
        int kind = it->data(0, ROLE_SMK).toInt(), idx = it->data(0, ROLE_SMI).toInt(), done = 0;
        sm_sel_kind = kind; sm_sel_idx = idx;
        auto fn = [kind, idx, &done] { done = sm_dblclk(kind, idx); };
        if (withGL) withGL(fn); else fn();
        if (done) QMetaObject::invokeMethod(this, [this] { refresh(); emit acted(); }, Qt::QueuedConnection);   /* ours: the rebuild after the event (refresh deletes the items) */
    }));
    connect(tree_, &QTreeWidget::itemExpanded, this, [openFlag](QTreeWidgetItem *it) { openFlag(it, true); });
    connect(tree_, &QTreeWidget::itemCollapsed, this, [openFlag](QTreeWidgetItem *it) { openFlag(it, false); });
    connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pt) {
        QTreeWidgetItem *it = tree_->itemAt(pt);
        int k = it ? it->data(0, ROLE_SMK).toInt() : 0;   /* row kinds: 1 body made here, 2 its feature, 3 part solid, 4 its op, 5 its Stop Op, 6 a brick row (TPR-8) */
        QMenu *m = popupMenu(k == 5 || k == 6 ? 3 : k, k >= 2 ? it->data(0, ROLE_SMI).toInt() : -1, tree_->viewport()->mapToGlobal(pt));   /* kinds 3 / 5 / 6: the part solid's index (Regen Solid) */
        (void)m;
    });
}
void SolidsManager::dumpRowPos(QWidget *top) const {
    for (QTreeWidgetItemIterator i(tree_); *i; ++i) {
        QTreeWidgetItem *it = *i; QRect r = tree_->visualItemRect(it); if (!r.isValid() || r.isEmpty()) continue;
        QPoint c = tree_->viewport()->mapTo(top, r.center());
        printf("    smrow kind %d idx %d '%s' at %d,%d\n", it->data(0, ROLE_SMK).toInt(), it->data(0, ROLE_SMI).toInt(), it->text(0).toUtf8().constData(), c.x(), c.y());
    }
}
QMenu *SolidsManager::popupMenu(int rowKind, int rowFeat, const QPoint &global) {
    QMenu *m = new QMenu(this); m->setAttribute(Qt::WA_DeleteOnClose);
    auto run = [this, rowFeat](int act) {
        auto fn = [act, rowFeat] { sm_menu_act(act, rowFeat); };
        if (withGL) withGL(fn); else fn();
        refresh(); emit acted();
    };
    auto fillSub = [run](QMenu *sm, const SmItem *items, int n) {
        for (int i = 0; i < n; i++) {
            QAction *a = sm->addAction(QString::fromUtf8(items[i].t)); int act = items[i].act;
            a->setEnabled(act != SM_NONE);
            if (act != SM_NONE) QObject::connect(a, &QAction::triggered, sm, [run, act] { run(act); });
            if (items[i].sep) sm->addSeparator();
        }
    };
    SmItem it[24]; int n = sm_menu(rowKind, rowFeat, it, 24);
    for (int i = 0; i < n; i++) {
        if (it[i].act < 0) { QMenu *sm = m->addMenu(QString::fromUtf8(it[i].t));
            if (it[i].act == SM_SUB_SOLIDS) fillSub(sm, SM_SOLIDS, SM_NSOLIDS); else fillSub(sm, SM_PREP, SM_NPREP); }
        else { QAction *a = m->addAction(QString::fromUtf8(it[i].t)); int act = it[i].act; a->setEnabled(act != SM_NONE);
            if (act != SM_NONE) connect(a, &QAction::triggered, this, [run, act] { run(act); }); }
        if (it[i].sep) m->addSeparator();
    }
    m->popup(global);                                  /* non-blocking (the test runs grab it with the window) */
    return m;
}
void SolidsManager::refresh() {
    filling_ = true;
    QSignalBlocker block(tree_);                        /* the rebuild's own expand / collapse are not the user's */
    sm_init();
    tree_->clear();
    QIcon solid = Icons::icon("#strip:opmanres_BMP_749.png:0");
    /* a part solid's row with its history (core_ui sm_psolid_* / sm_pop_*); UNDER: the op row whose tool it is (mc_add_tool_to_dialog), else the tree */
    std::function<void(int, QTreeWidgetItem *, int)> addPart = [&](int i, QTreeWidgetItem *under, int depth) {
        auto *it = under ? new QTreeWidgetItem(under, QStringList(QString::fromUtf8(sm_psolid_text(i)))) : new QTreeWidgetItem(tree_, QStringList(QString::fromUtf8(sm_psolid_text(i)))); it->setIcon(0, solid);
        it->setData(0, ROLE_SMK, 3); it->setData(0, ROLE_SMI, i);
        if (sm_sel_kind == 3 && sm_sel_idx == i) it->setSelected(true);
        const Solid *so = &F.solids[i];
        for (int k = 0; so->hist_ok && k <= so->nops; k++) {
            if (k == so->pos) {                               /* HistDlg_addStop: "Stop Op" after the history position */
                auto *c = new QTreeWidgetItem(it, QStringList(QString::fromUtf8(SM_STOP_TEXT))); c->setIcon(0, Icons::icon(QString::fromUtf8(SM_STOP_ICON)));
                c->setData(0, ROLE_SMK, 5); c->setData(0, ROLE_SMI, i);
                if (sm_sel_kind == 5 && sm_sel_idx == i) c->setSelected(true);
            }
            if (k == so->nops) break;
            int key_i = i * 1024 + k; bool sel = sm_sel_kind == 4 && sm_sel_idx == key_i; char key[80]; sm_pop_icon(i, k, sel, key, sizeof key);
            auto *c = new QTreeWidgetItem(it, QStringList(QString::fromUtf8(sm_pop_text(i, k)))); c->setIcon(0, Icons::icon(QString::fromUtf8(key)));
            { char ok[80]; if (sm_pop_overlay(i, k, ok, sizeof ok)) {          /* HistDlg_setOpFlags: the dirty / invalid overlay over the image */
                QPixmap base = Icons::icon(QString::fromUtf8(key)).pixmap(16, 16); QPainter pt(&base);
                pt.drawPixmap(0, 0, Icons::icon(QString::fromUtf8(ok)).pixmap(16, 16)); pt.end(); c->setIcon(0, QIcon(base)); } }
            c->setData(0, ROLE_SMK, 4); c->setData(0, ROLE_SMI, key_i);
            if (sel) c->setSelected(true);
            int ts[64], nt = depth < 8 ? pe_op_tools(i, k, ts, 64) : 0;   /* the tool solids of the op (slot 38) */
            for (int j = 0; j < nt; j++) addPart(ts[j], c, depth + 1);
            if (nt) c->setExpanded(so->ops[k].f11 != 0);      /* mc_op_isExpanded: op +0xb */
        }
        for (int k = 0, nb = sm_brick_nrows(i); k < nb; k++) {   /* TPR-8: a brick made here - Body and the toolpath ops Model Prep moved to it (no actions: kind 6) */
            char key[80]; sm_brick_icon(k, 0, key, sizeof key);
            auto *c = new QTreeWidgetItem(it, QStringList(QString::fromUtf8(sm_brick_text(k)))); c->setIcon(0, Icons::icon(QString::fromUtf8(key)));
            c->setData(0, ROLE_SMK, 6); c->setData(0, ROLE_SMI, i);
            if (k == nb - 1) { auto *s = new QTreeWidgetItem(it, QStringList(QString::fromUtf8(SM_STOP_TEXT))); s->setIcon(0, Icons::icon(QString::fromUtf8(SM_STOP_ICON))); s->setData(0, ROLE_SMK, 6); s->setData(0, ROLE_SMI, i); }
        }
        it->setExpanded(i < 512 && sm_psolid_open[i]);
    };
    for (int i = 0; loaded && i < F.nsolids; i++) if (sm_psolid_top(i)) addPart(i, nullptr, 0);   /* (a deleted part solid - sld_delete drops it - is hidden until Undo; a tool solid is under its op) */
    for (int b = 0; b < nsbodies; b++) {                      /* bodies made here */
        if (!SM_LISTED(&sbodies[b])) continue;                /* a Boolean's tool solid: hidden (sld_solid_is_tool); a deleted solid (sld_delete); a solid whose first op failed at its regeneration stays (solid25.h nobody) */
        auto *it = new QTreeWidgetItem(tree_, QStringList("Solid")); it->setIcon(0, solid);
        it->setData(0, ROLE_SMK, 1); it->setData(0, ROLE_SMI, b);
        if (sm_sel_kind == 1 && sm_sel_idx == b) it->setSelected(true);
        auto addStop = [&]() {                                /* HistDlg_addStop at the history position (core_ui sm_feat_stop); ours: the row acts as its solid's
                                                                 (kind 1) - moving the bar (rolling back a solid made here) is not ported */
            auto *c = new QTreeWidgetItem(it, QStringList(QString::fromUtf8(SM_STOP_TEXT))); c->setIcon(0, Icons::icon(QString::fromUtf8(SM_STOP_ICON)));
            c->setData(0, ROLE_SMK, 1); c->setData(0, ROLE_SMI, b);
        };
        int stop = sm_feat_stop(b);
        for (int i = 0; i < nfeats && i < 4096; i++) if (feat_body[i] == b) {
            if (i == stop) addStop();
            bool sel = sm_sel_kind == 2 && sm_sel_idx == i; char key[64]; sm_feat_icon(i, sel, key, sizeof key);
            auto *c = new QTreeWidgetItem(it, QStringList(QString::fromUtf8(sm_feat_text(i)))); c->setIcon(0, Icons::icon(QString::fromUtf8(key)));
            { char ok[64]; if (sm_feat_overlay(i, ok, sizeof ok)) {           /* HistDlg_setOpFlags: the invalid overlay of a failed op */
                QPixmap base = Icons::icon(QString::fromUtf8(key)).pixmap(16, 16); QPainter pt(&base);
                pt.drawPixmap(0, 0, Icons::icon(QString::fromUtf8(ok)).pixmap(16, 16)); pt.end(); c->setIcon(0, QIcon(base)); } }
            c->setData(0, ROLE_SMK, 2); c->setData(0, ROLE_SMI, i);
            if (sel) c->setSelected(true);
        }
        if (stop < 0) addStop();
        it->setExpanded(b >= 512 || sm_body_open[b]);
    }
    filling_ = false;
}

/* ------------------------------------------------------------------------------------------------ Planes */
/* Planes manager tab: opmanres dialog 457 "Planes" (list 1392); list columns FUN_18040b1f0 (decomp/mastercam_planes.c):
   opmanres 1948 "Name", 59399 "G", 3058 "WCS", 126 "C", 127 "T", 1949 "Display", 1947 "Offset", 1998 "Coordinate";
   rows and cells: PlanesMgrBar FUN_18040b9d0 / SetPlanesListIcons FUN_180412640 (core_ui cui_planes.c planes_mgr_row). NOT DECODED: the row
   icons, selection and the fields under the list. */
PlanesManager::PlanesManager(QWidget *p) : QWidget(p) {
    auto *v = new QVBoxLayout(this); v->setContentsMargins(2, 2, 2, 2);
    auto *t = tab_ = new QTableWidget(0, 8, this);
    t->verticalHeader()->hide(); t->setEditTriggers(QAbstractItemView::NoEditTriggers); t->setSelectionMode(QAbstractItemView::NoSelection);
    v->addWidget(t);
    refresh();
}
void PlanesManager::refresh() {
    QTableWidget *t = tab_; int n = qc_planes_mgr_rows(); char buf[512]; char *cells[8];
    t->setHorizontalHeaderLabels({ "Name", QString::fromUtf8(qc_planes_mgr_g_header()), "WCS", "C", "T", "Display", "Offset", "Coordinate" });
    t->setRowCount(n);
    for (int i = 0; i < n; i++) {
        qc_planes_mgr_row(i, cells, buf, sizeof buf);
        for (int c = 0; c < 8; c++) t->setItem(i, c, new QTableWidgetItem(QString::fromUtf8(cells[c])));
    }
    for (int c = 0; c < 8; c++) { int w0 = t->columnWidth(c); t->resizeColumnToContents(c); t->setColumnWidth(c, std::max(w0, t->columnWidth(c))); }   /* ours: as resizeEvent */
}
void PlanesManager::resizeEvent(QResizeEvent *e) {      /* default widths NOT DECODED: drawn as Name 1/3, the rest shared (as mcamui) */
    QWidget::resizeEvent(e);
    int lw = tab_->viewport()->width(), c0 = lw / 3;
    tab_->setColumnWidth(0, c0); for (int c = 1; c < 8; c++) tab_->setColumnWidth(c, (lw - c0) / 7);
    /* ours (textfit 2026-11-17): a column never narrower than its header / cells (the list scrolls sideways instead) */
    for (int c = 0; c < 8; c++) { int w0 = tab_->columnWidth(c); tab_->resizeColumnToContents(c); tab_->setColumnWidth(c, std::max(w0, tab_->columnWidth(c))); }
}

/* ------------------------------------------------------------------------------------------------ Levels */
/* Levels manager tab - opmanres dialog 459 "Levels" = CSelLevel in manager mode (DAT_1809af313 = 0; formats/level_picker.md
   "Level Manager"; decomp/level_picker): list 1390, columns FUN_1802491d0: opmanres 1979 "Number", 3273 "Visible", 1948 "Name",
   3275 "Entities", 3274 "Level Set"; a row (FUN_18047d890 d4.txt 828-878) = the number, the Visible mark (isVisible), the name and
   the level set (the stored name split on '~', FUN_1804788a0), LevelData::getEntityCount. Rows = the Display radio's filter
   (FUN_18047c950; the radio is the list_level global shared with the picker; core_ui level_list_rows). Column 0's image: 0x65bc
   for the main level, 0x65bd for the others (image list d4.txt 459-473, LVN item image local_e4 = level == main_level d4.txt
   163); the main level's row filled 0x00FFFF (yellow), 0x00FF00 when selected (CDC::FillSolidRect, d4.txt 232-239).
   The form: Number 1359 = the main level (FUN_18047b6b0 d3.txt 247: MCLong::Init(main_level)); Enter / focus out = FUN_180477e30
   (core_ui level_mgr_set_main); Name 1313 = the main level's name, every edit renames the Number's level (FUN_180477b20,
   core_ui level_mgr_rename). NOT DECODED / NOT PORTED (greyed): Level set 1315 (its Enter posts UWM_ENDLABELEDIT to the row,
   FUN_180476d80), the in-place edits, the toolbar, the "main level visible" / "only main visible" check boxes, the right-click
   menus, the Delete key. */
LevelsManager::LevelsManager(QWidget *p) : QWidget(p) {
    auto *v = new QVBoxLayout(this); v->setContentsMargins(2, 2, 2, 2);
    tab_ = new QTableWidget(0, 5, this);
    tab_->setHorizontalHeaderLabels({ "Number", "Visible", "Name", "Entities", "Level Set" });
    tab_->verticalHeader()->hide(); tab_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tab_->setSelectionBehavior(QAbstractItemView::SelectRows); tab_->setSelectionMode(QAbstractItemView::SingleSelection);   /* LVS_EX_FULLROWSELECT (style 0x21, d4.txt 475) */
    tab_->setIconSize(QSize(16, 16));
    v->addWidget(tab_, 1);
    /* NM_CLICK on the Visible cell without Ctrl / Shift (FUN_1804775c0 -> FUN_180479960 column 1): toggle (core_bridge qc_level_vis_click) */
    connect(tab_, &QTableWidget::cellClicked, this, [this](int r, int c) {
        if (c != 1 || (QGuiApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) return;
        QTableWidgetItem *n = tab_->item(r, 0); if (!n) return;
        qc_level_vis_click(n->text().toInt()); refresh(); emit levelsChanged(); });
    /* NM_DBLCLK on subitem 0 (LevelListCtl FUN_180248f50 -> CSelLevel FUN_180479c20): the row's level made the main level, the form
       refilled (core_ui level_mgr_dblclick); other subitems' in-place edits NOT PORTED */
    connect(tab_, &QTableWidget::cellDoubleClicked, this, [this](int r, int c) {
        if (c != 0) return;
        QTableWidgetItem *n = tab_->item(r, 0); if (!n) return;
        level_mgr_dblclick(n->text().toInt()); num_->clearFocus(); name_->clearFocus(); refresh(); emit levelsChanged(); });
    connect(tab_, &QTableWidget::itemSelectionChanged, this, [this] { if (!filling_) refresh(); });   /* the main row's fill follows the selection */
    auto *form = new QWidget(this); auto *g = new QGridLayout(form); g->setContentsMargins(4, 4, 4, 4);
    static const char *lab[3] = { "Number:", "Name:", "Level set:" };
    for (int k = 0; k < 3; k++) {
        g->addWidget(new QLabel(lab[k]), k, 0); auto *e = new QLineEdit; g->addWidget(e, k, 1, 1, 3);
        (k == 0 ? num_ : k == 1 ? name_ : set_) = e;
    }
    connect(num_, &QLineEdit::editingFinished, this, [this] { if (!filling_ && num_->isModified()) commitNumber(); });   /* EN_KILLFOCUS / Enter, EM_GETMODIFY */
    connect(name_, &QLineEdit::textEdited, this, [this](const QString &t) { if (!filling_) nameEdited(t); });   /* EN_UPDATE of a modified edit */
    set_->setEnabled(false); set_->setToolTip("Level set: NOT DECODED (FUN_180476d80)");
    static const char *disp[4] = { "Used", "Named", "Used or named", "Range" };
    g->addWidget(new QLabel("Display:"), 3, 0);
    for (int k = 0; k < 4; k++) {
        radio_[k] = new QRadioButton(disp[k]); radio_[k]->setAutoExclusive(false); g->addWidget(radio_[k], 3 + k, 1, 1, 3);
        /* the radio handlers (d2.txt 398-465): list_level = the index, the rows rebuilt, the range edits enabled only for Range */
        connect(radio_[k], &QRadioButton::clicked, this, [this, k] { if (filling_) return; ldlg_radio = k; refresh(); });
    }
    lo_ = new QLineEdit; hi_ = new QLineEdit; g->addWidget(lo_, 7, 1); g->addWidget(hi_, 7, 2);
    /* 744 / 301: a changed value on kill focus rebuilds the list (FUN_180476e20 d2.txt 920-946); low >= 1, high <= 2e9 */
    connect(lo_, &QLineEdit::editingFinished, this, [this] { if (filling_ || ldlg_radio != 3) return; snprintf(ldlg_lo_t, 16, "%s", lo_->text().toUtf8().constData()); ldlg_range_commit(0); refresh(); });
    connect(hi_, &QLineEdit::editingFinished, this, [this] { if (filling_ || ldlg_radio != 3) return; snprintf(ldlg_hi_t, 16, "%s", hi_->text().toUtf8().constData()); ldlg_range_commit(1); refresh(); });
    v->addWidget(form);
}
void LevelsManager::commitNumber() {
    QByteArray t = num_->text().toUtf8();
    if (level_mgr_set_main(t.constData())) { scene_reupload(); overlay_dirty = 1; }
    num_->setModified(false); refresh(); emit levelsChanged();
}
void LevelsManager::nameEdited(const QString &t) {
    int n = num_->text().toInt(); if (n <= 0) return;
    /* FUN_180477b20: only when the Number's level has a row in the list (the loop over the rows' column 0) */
    bool row = false; for (int r = 0; r < tab_->rowCount(); r++) if (tab_->item(r, 0) && tab_->item(r, 0)->text().toInt() == n) row = true;
    if (!row) return;
    level_mgr_rename(n, Cp1252::fromQ(t).constData());
    refresh(); emit levelsChanged();
}
void LevelsManager::resizeEvent(QResizeEvent *e) {      /* default widths FUN_180247e90, u = list width / 40: Number 7u, Visible
                                                           6u, Name width - 32u, Entities 8u, Level Set 7u */
    QWidget::resizeEvent(e);
    /* the list's own size follows from the layout after this event (textfit 2026-11-17: the widths were taken from the
       list's old viewport, e.g. a hidden tab's, and the headers were cut): the next turn of the event loop */
    QTimer::singleShot(0, this, [this] {
        double lw = tab_->viewport()->width(), u = lw / 40.0;
        int w[5] = { (int)(7 * u), (int)(6 * u), (int)(lw - 32 * u), (int)(8 * u), (int)(7 * u) };
        for (int c = 0; c < 5; c++) tab_->setColumnWidth(c, w[c]);
    });
}
void LevelsManager::refresh() {
    filling_ = true;
    level_list_state();
    int selLevel = -1; if (tab_->currentRow() >= 0 && tab_->item(tab_->currentRow(), 0) && !tab_->selectedItems().isEmpty()) selLevel = tab_->item(tab_->currentRow(), 0)->text().toInt();
    tab_->setRowCount(0);
    static int rows[4096]; int nr = qc_loaded() ? level_list_rows(ldlg_radio, -1, rows, 4096) : 0;
    static const QIcon icMain(Icons::icon("#file:opmanres_BMP_26044.png", 16, 16)), icOther(Icons::icon("#file:opmanres_BMP_26045.png", 16, 16));
    for (int k = 0; k < nr; k++) {
        int l = rows[k], r = tab_->rowCount(); tab_->insertRow(r);
        char nm[0x134], st[0x134]; level_name_split(l, nm, sizeof nm, st, sizeof st);
        auto *n = new QTableWidgetItem(l == geo_level ? icMain : icOther, QString::number(l)); tab_->setItem(r, 0, n);
        {   /* the Visible mark (FUN_180249e00(row, 1, isVisible), LevelListCtl d4.txt 864-865); its glyph (the custom draw) NOT
               DECODED: a check state here */
            auto *it = new QTableWidgetItem; it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable); it->setCheckState(qc_level_visible(l) ? Qt::Checked : Qt::Unchecked);
            tab_->setItem(r, 1, it); }
        tab_->setItem(r, 2, new QTableWidgetItem(Cp1252::toQ(nm)));
        tab_->setItem(r, 3, new QTableWidgetItem(QString::number(level_ent_count(l))));
        tab_->setItem(r, 4, new QTableWidgetItem(Cp1252::toQ(st)));
        if (l == geo_level) { QColor bg = l == selLevel ? QColor(0, 255, 0) : QColor(255, 255, 0); for (int c = 0; c < 5; c++) { tab_->item(r, c)->setBackground(bg); tab_->item(r, c)->setForeground(Qt::black); } }
        if (l == selLevel) tab_->selectRow(r);
    }
    if (!num_->hasFocus()) { num_->setText(qc_loaded() ? QString::number(geo_level) : QString()); num_->setModified(false); }
    if (!name_->hasFocus()) { char nm[0x134] = "", st[0x134] = ""; if (qc_loaded()) level_name_split(geo_level, nm, sizeof nm, st, sizeof st); name_->setText(Cp1252::toQ(nm)); set_->setText(Cp1252::toQ(st)); }
    for (int k = 0; k < 4; k++) radio_[k]->setChecked(ldlg_radio == k);
    lo_->setText(QString::number(ldlg_lo)); hi_->setText(QString::number(ldlg_hi)); lo_->setEnabled(ldlg_radio == 3); hi_->setEnabled(ldlg_radio == 3);
    filling_ = false;
}
bool LevelsManager::testSet(const QString &key, const QString &v) {
    if (key == "num") { num_->setFocus(); num_->setText(v); num_->setModified(true); emit num_->editingFinished(); num_->clearFocus(); return true; }
    if (key == "name") { name_->setFocus(); for (int i = 1; i <= v.size(); i++) { name_->setText(v.left(i)); emit name_->textEdited(name_->text()); } name_->clearFocus(); return true; }
    if (key == "radio") { radio_[qBound(0, v.toInt(), 3)]->click(); return true; }
    if (key == "dblclick") {   /* ours (tests): a double-click on the Number cell of the row of level v */
        for (int r = 0; r < tab_->rowCount(); r++) if (tab_->item(r, 0) && tab_->item(r, 0)->text().toInt() == v.toInt()) { emit tab_->cellDoubleClicked(r, 0); return true; }
        return false; }
    return false;
}
void LevelsManager::dump() const {
    printf("    lmgr number '%s' name '%s' set '%s' radio %d\n", num_->text().toUtf8().constData(), name_->text().toUtf8().constData(), set_->text().toUtf8().constData(), ldlg_radio);
    for (int r = 0; r < tab_->rowCount(); r++)
        printf("      lmrow %s vis %d name '%s' ents %s set '%s'%s\n", tab_->item(r, 0)->text().toUtf8().constData(), tab_->item(r, 1)->checkState() == Qt::Checked,
               tab_->item(r, 2)->text().toUtf8().constData(), tab_->item(r, 3)->text().toUtf8().constData(), tab_->item(r, 4)->text().toUtf8().constData(),
               tab_->item(r, 0)->text().toInt() == geo_level ? " main" : "");
}

/* ------------------------------------------------------------------------------------------------ Recent Functions */
/* MCCore.UI RecentFunctionsManagerView (recentfunctionsmanagerview.baml): an ItemsControl of flat buttons (Padding 8,
   transparent), each the command's small icon (right margin 7) + its tooltip text; a click runs the command.
   StackPanel vertical when the panel is at least 64 px high. Newest first, up to config 4023. */
RecentManager::RecentManager(CommandSink sink, QWidget *p) : QWidget(p), sink_(sink) {
    auto *outer = new QVBoxLayout(this); outer->setContentsMargins(0, 0, 0, 0);
    auto *sa = new QScrollArea(this); sa->setWidgetResizable(true); sa->setFrameShape(QFrame::NoFrame);
    auto *inner = new QWidget; box_ = new QVBoxLayout(inner); box_->setContentsMargins(0, 0, 0, 0); box_->setSpacing(0); box_->addStretch(1);
    sa->setWidget(inner); outer->addWidget(sa);
}
void RecentManager::refresh(const QStringList &recent) {
    while (box_->count() > 1) { QLayoutItem *it = box_->takeAt(0); retireWidget(it->widget()); delete it; }   /* retire.h: a click on a row refreshes this list */
    for (int i = 0; i < recent.size(); i++) {
        auto *b = new QToolButton; b->setAutoRaise(true); b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setIcon(Icons::icon(recent[i])); b->setIconSize(QSize(16, 16)); b->setText(recent[i]);
        b->setStyleSheet("QToolButton { padding: 8px; text-align: left; }");
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        QString t = recent[i];
        connect(b, &QToolButton::clicked, this, [this, t] { sink_.run(t); });
        box_->insertWidget(i, b);
    }
}
