#include "probedlg.h"
#include "bpdlg.h"
#include "icons.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDrag>
#include <QListWidget>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cstdio>
#include <cstring>

/* mcproberes dialog 101 "Probing Dialog" (445 x 277 du; ~/mastercam-re/work/probe/res/mcproberes_dialogs.tsv), formats/probe_dialog.md.
   - Layout: CMCProbeDlg FUN_180011140 (mcprobe_all.c): the rebar over the whole width, the tree a third of the width, right of it the
     grid above the help pane (half the height each), OK / Cancel / Apply / Help at the right end, 11 px apart and from the edges.
   - Toolbars: FUN_180008e60's bands (mcproberes TOOLBAR 3001, 3019, 3004, 3007, 3010, 3013), their button images from the user's icon
     pack (tools/extract_icons.py probing(); without it the command's text), tool tips = the strings of the command ids.
   - Buttons: UIDialog::AddDefaultBitmapButtons (uictrls 7003 / 7005 / 7004 / 7006). Apply (12321): enabled, no handler in CMCProbeDlg's
     message map (formats/probe.md 16.2). Help: no help viewer (PRB-32), disabled.
   - Tree rows: CpvwTreeItem FUN_1800888a0: icon (PP_resResources_EN bitmap 104) + "<type>: <name>"; the menu 0x1800630c0.
   - Grid: prpCollectionViewerCtrl: name / value columns, in-place editor on the selected row only, positions as three fields X Y Z
     (FUN_18005a380), a tolerance's upper over its lower value (FUN_18002e650), "..." when the edit flags have bit 2. */
namespace {
struct TbBtn { int id, cell; const char *tip; };
struct TbBar { int strip, stripOff; QVector<TbBtn> b; };          /* stripOff: the greyed strip, 0 = none */
const QVector<TbBar> BARS = {
    { 3002, 3003, { { 32785, 0, "Cut" }, { 32786, 1, "Copy" }, { 32787, 2, "Paste" }, { 0, 0, "" }, { 32783, 3, "UnDo" }, { 32784, 4, "ReDo" } } },
    { 3021, 0, { { 32813, 0, "Configure" }, { 32820, 1, "Import/Attach" }, { 32815, 2, "Select Solid Edge Arc/Line" } } },
    { 3005, 3006, { { 32791, 0, "Measure Point" }, { 32792, 1, "Measure Line" }, { 32793, 2, "Measure Circle" }, { 0, 0, "" }, { 32794, 3, "Measure Plane" },
                    { 32795, 4, "Measure 2D Corner" }, { 32796, 5, "Measure 3D Corner" }, { 0, 0, "" }, { 32797, 6, "Measure Web Pocket" } } },
    { 3008, 3009, { { 32798, 0, "Constructed Point" }, { 32822, 1, "Constructed Line" }, { 32799, 2, "Constructed Circle" }, { 32800, 3, "Constructed Plane" } } },
    { 3011, 3012, { { 32801, 0, "Inspection Cycle" }, { 0, 0, "" }, { 32802, 1, "Machine Update" }, { 32803, 2, "G-Code Block" }, { 0, 0, "" }, { 32804, 3, "Probe Calibration" },
                    { 32805, 4, "Tool Setting" }, { 0, 0, "" }, { 32806, 5, "Reporting" }, { 32807, 6, "Custom Macro" } } },
    { 3014, 3015, { { 32808, 0, "If... Then" }, { 32809, 1, "Else If" }, { 32810, 2, "Else" }, { 32811, 3, "GoTo" }, { 32812, 4, "Label" } } },
};
QPixmap cell(const QString &strip, int k, int w, int h) { return probeCell(strip, k, w, h); }
/* a string of the user's PP_resResources_EN; "(id)" without it (PRB-7: no Renishaw text here) */
QString str(int id) { const char *s = pd_string(id); return s && *s ? QString::fromUtf8(s) : QString("(%1)").arg(id); }

/* the rename editor: "<type>: <name>" with the prefix kept (FUN_180088610 / FUN_18008aca0), 64 characters of name */
class TreeDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    std::function<void(const QByteArray &)> rename;
    QWidget *createEditor(QWidget *p, const QStyleOptionViewItem &, const QModelIndex &ix) const override {
        char pre[300], nm[300]; pd_row_name(ix.data(Qt::UserRole).toInt(), pre, sizeof pre, nm, sizeof nm);
        auto *e = new QLineEdit(p); QString q = QString::fromUtf8(pre); e->setMaxLength(q.size() + 64); e->setProperty("pre", q);
        QObject::connect(e, &QLineEdit::textEdited, e, [e, q](const QString &t) { if (!t.startsWith(q)) { e->setText(q + (t.size() > q.size() ? t.mid(q.size()) : QString())); } });
        return e;
    }
    void setEditorData(QWidget *w, const QModelIndex &ix) const override {
        auto *e = static_cast<QLineEdit *>(w); char pre[300], nm[300]; pd_row_name(ix.data(Qt::UserRole).toInt(), pre, sizeof pre, nm, sizeof nm);
        QString q = QString::fromUtf8(pre); e->setText(q + QString::fromUtf8(nm)); e->setSelection(q.size(), int(strlen(nm)));
    }
    void setModelData(QWidget *w, QAbstractItemModel *, const QModelIndex &ix) const override {
        auto *e = static_cast<QLineEdit *>(w); QString n = e->text().mid(e->property("pre").toString().size()); char pre[300], nm[300];
        pd_row_name(ix.data(Qt::UserRole).toInt(), pre, sizeof pre, nm, sizeof nm);
        if (n != QString::fromUtf8(nm) && rename) rename(n.toUtf8());
    }
};

}

/* ------------------------------------------------------------------------------------------------ the tree */
ProbeTree::ProbeTree(QWidget *parent) : QTreeWidget(parent) {
    setHeaderHidden(true); setObjectName("probetree"); setSelectionMode(QAbstractItemView::ExtendedSelection); setEditTriggers(QAbstractItemView::NoEditTriggers);
    setDragEnabled(true); setAcceptDrops(true); setDragDropMode(QAbstractItemView::InternalMove); setContextMenuPolicy(Qt::CustomContextMenu); setIconSize(QSize(16, 16));
    setIndentation(16); setUniformRowHeights(true);
}
int ProbeTree::at(const QPoint &p, int *pos) const {
    QTreeWidgetItem *it = itemAt(p); if (!it) return -1;
    QRect r = visualItemRect(it); int two = r.height() * 2 / 3, b = r.top() + r.height();
    *pos = p.y() < b - two ? 1 : p.y() <= b - two / 2 ? 3 : 2;
    return it->data(0, Qt::UserRole).toInt();
}
void ProbeTree::startDrag(Qt::DropActions) {
    if (!pd_cmd_enabled(32786)) return;
    auto *d = new QDrag(this); auto *m = new QMimeData; m->setData("application/x-apprenticecam-probe", "1"); d->setMimeData(m);
    d->exec(Qt::CopyAction | Qt::MoveAction, Qt::MoveAction);
}
void ProbeTree::dragEnterEvent(QDragEnterEvent *e) { if (e->source() == this) e->accept(); else e->ignore(); }
void ProbeTree::dragMoveEvent(QDragMoveEvent *e) {
    int pos = 0, r = at(e->position().toPoint(), &pos); bool ok = e->source() == this && r >= 0 && pd_drop_ok(r, pos);
    markRow_ = ok ? r : -1; markPos_ = pos; viewport()->update();
    if (ok) { e->setDropAction(e->modifiers() & Qt::ControlModifier ? Qt::CopyAction : Qt::MoveAction); e->accept(); } else e->ignore();
}
void ProbeTree::dragLeaveEvent(QDragLeaveEvent *) { markRow_ = -1; viewport()->update(); }
void ProbeTree::dropEvent(QDropEvent *e) {
    int pos = 0, r = at(e->position().toPoint(), &pos); bool copy = e->modifiers() & Qt::ControlModifier; markRow_ = -1;
    if (r >= 0 && drop) drop(r, pos, copy);
    e->setDropAction(Qt::CopyAction); e->accept();          /* the core moved the statements: the view removes nothing */
}
void ProbeTree::paintEvent(QPaintEvent *e) {
    QTreeWidget::paintEvent(e); if (markRow_ < 0) return;
    for (QTreeWidgetItemIterator i(this); *i; ++i) if ((*i)->data(0, Qt::UserRole).toInt() == markRow_) {
        QRect r = visualItemRect(*i); QPainter p(viewport()); p.setPen(palette().color(QPalette::Text));
        if (markPos_ == 3) p.drawRect(r.adjusted(0, 0, -1, -1)); else { int y = markPos_ == 1 ? r.top() : r.bottom(); p.drawLine(r.left(), y, viewport()->width(), y); }
    }
}

/* ------------------------------------------------------------------------------------------------ the dialog */
/* the sizing border's corner (as the Tool Manager's grip) */
class PdGrip : public QWidget {
public:
    PdGrip(ProbeDialog *d, QWidget *parent) : QWidget(parent), d_(d) { setObjectName("pdgrip"); setCursor(Qt::SizeFDiagCursor); resize(11, 11); }
protected:
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.setPen(QColor(150, 156, 165)); for (int k = 2; k < 11; k += 4) p.drawLine(width() - 1, height() - 1 - k, width() - 1 - k, height() - 1); }
    void mousePressEvent(QMouseEvent *e) override { start_ = e->globalPosition().toPoint(); size0_ = parentWidget()->size(); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & Qt::LeftButton) { QPoint dd = e->globalPosition().toPoint() - start_; d_->resizeBody(size0_.width() + dd.x(), size0_.height() + dd.y()); } }
private:
    ProbeDialog *d_; QPoint start_; QSize size0_;
};

ProbeDialog::ProbeDialog(QWidget *parent) : FloatDlg("Probing Dialog", parent) {
    setObjectName("probedlg");
    setBodySize(chainDu(this, 0, 0, 445, 277).size());
    QWidget *b = body();
    for (const TbBar &bar : BARS) {
        auto *w = new QWidget(b);
        for (const TbBtn &t : bar.b) {
            if (!t.id) { auto *f = new QFrame(w); f->setFrameShape(QFrame::VLine); f->setFrameShadow(QFrame::Sunken); continue; }
            auto *q = new QToolButton(w); q->setAutoRaise(true); q->setFocusPolicy(Qt::NoFocus); q->setToolTip(t.tip); q->setIconSize(QSize(24, 24));
            QIcon ic; QPixmap on = cell(QString("mcproberes_BMP_%1.png").arg(bar.strip), t.cell, 24, 24), off = bar.stripOff ? cell(QString("mcproberes_BMP_%1.png").arg(bar.stripOff), t.cell, 24, 24) : QPixmap();
            if (!on.isNull()) { ic.addPixmap(on); if (!off.isNull()) ic.addPixmap(off, QIcon::Disabled); q->setIcon(ic); } else q->setText(t.tip);
            int id = t.id; connect(q, &QToolButton::clicked, this, [this, id] { command(id); });
            tb_.insert(id, q);
        }
        bars_ << w;
    }
    tree_ = new ProbeTree(b);
    auto *td = new TreeDelegate(tree_); tree_->setItemDelegate(td);
    td->rename = [this](const QByteArray &n) { run([n] { pd_rename(n.constData()); }); };
    tree_->drop = [this](int r, int p, bool c) { run([r, p, c] { pd_drop(r, p, c); }); };
    grid_ = new ProbeGrid(b); grid_->run = [this](const std::function<void()> &fn) { run(fn); };
    gcode_ = new QPlainTextEdit(b); gcode_->setObjectName("probegcode"); gcode_->setLineWrapMode(QPlainTextEdit::NoWrap); gcode_->hide(); gcode_->installEventFilter(this);
    empty_ = new QLabel(b); empty_->setAlignment(Qt::AlignCenter); empty_->setFrameShape(QFrame::StyledPanel); empty_->hide();
    help_ = grid_->help = new ProbeHelp(b);
    msg_ = new QLabel(b); msg_->setObjectName("probemsg");
    static const struct { int bmp; const char *tip; } pb[4] = { { 7003, "OK" }, { 7005, "Cancel" }, { 7004, "Apply" }, { 7006, "Help" } };
    for (int k = 0; k < 4; k++) {
        btn_[k] = new QPushButton(b); QString img = QString("#file:uictrls_BMPK_%1.png").arg(pb[k].bmp);
        if (Icons::hasImage(img)) { btn_[k]->setIcon(Icons::icon(img, 40, 20)); btn_[k]->setIconSize(QSize(40, 20)); } else btn_[k]->setText(pb[k].tip);
        btn_[k]->setToolTip(pb[k].tip); btn_[k]->setAutoDefault(false);
    }
    btn_[3]->setEnabled(false);
    connect(btn_[0], &QPushButton::clicked, this, [this] { commitGcode(); run([] { probedlg_ok(); }); });
    connect(btn_[1], &QPushButton::clicked, this, [this] { run([] { probedlg_cancel(); }); });
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { probedlg_cancel(); }); });
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (filling_) return;
        commitGcode();
        QList<int> v; for (QTreeWidgetItem *it : tree_->selectedItems()) v << it->data(0, Qt::UserRole).toInt();
        int c = tree_->currentItem() ? tree_->currentItem()->data(0, Qt::UserRole).toInt() : -1;
        for (int r = 0; r < pd_row_count(); r++) pd_select_add(r, 0);
        std::sort(v.begin(), v.end()); for (int r : v) if (r != c) pd_select_add(r, 1);
        if (v.contains(c)) pd_select_add(c, 1);
        fillGrid(); for (auto i = tb_.begin(); i != tb_.end(); ++i) i.value()->setEnabled(pd_cmd_enabled(i.key()));
        emit changed();
    });
    connect(tree_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *it) { if (!filling_) folded_.insert(it->data(0, Qt::UserRole + 1).toUInt()); });
    connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *it) { if (!filling_) folded_.remove(it->data(0, Qt::UserRole + 1).toUInt()); });
    connect(tree_, &QTreeWidget::customContextMenuRequested, this, &ProbeDialog::treeMenu);
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *, int) { if (pd_stmt_can()) command(2200); });      /* FUN_180058060: the same as the menu's first item */
    bp_widget_font(this);
    grip_ = new PdGrip(this, b);
    layoutPanes();
}
/* the dialog is resizable (OnSize FUN_18000fcb0 -> FUN_180011140). Its smallest size: NOT DECODED (no WM_GETMINMAXINFO handler in
   CMCProbeDlg; MCDialog's not searched further); ours: the four buttons and some lines of the panes stay in sight */
void ProbeDialog::resizeBody(int w, int h) {
    QSize m = chainDu(this, 0, 0, 200, 140).size();
    setBodySize(QSize(qMax(w, m.width()), qMax(h, m.height()))); layoutPanes();
}
/* a band's buttons from (6, 1) on, wrapped at width W; returns its size */
static QSize layBand(QWidget *band, int W) {
    int x = 6, y = 1, rh = 0, mw = 0;
    for (QObject *o : band->children()) {
        auto *c = qobject_cast<QWidget *>(o); if (!c) continue;
        bool sep = !qobject_cast<QToolButton *>(c); QSize s = sep ? QSize(5, rh) : c->sizeHint();
        if (x > 6 && x + s.width() + 2 > W) { x = 6; y += rh; rh = 0; if (sep) s.setHeight(0); }
        c->setGeometry(x, y, s.width(), s.height()); x += s.width(); rh = qMax(rh, s.height()); mw = qMax(mw, x + 2);
    }
    return QSize(mw, y + rh + 1);
}
QString ProbeDialog::buttonsOutside() const {
    QString o; QRect all = const_cast<ProbeDialog *>(this)->body()->rect(); all.setBottom(tree_->geometry().top() - 1);
    for (auto i = tb_.begin(); i != tb_.end(); ++i) { QWidget *q = i.value(); QRect r(q->mapTo(const_cast<ProbeDialog *>(this)->body(), QPoint(0, 0)), q->size()); if (!all.contains(r) || q->visibleRegion().boundingRect() != q->rect()) o += QString(" %1").arg(i.key()); }
    return QString("%1x%2 buttons %3 outside:%4").arg(all.width()).arg(const_cast<ProbeDialog *>(this)->body()->height()).arg(tb_.size()).arg(o.isEmpty() ? " none" : o);
}
void ProbeDialog::layoutPanes() {
    int W = body()->width(), H = body()->height(), x = 0, y = 0, rh = 0;
    for (QWidget *w : bars_) {                           /* the rebar (FUN_180008e60: AddBar style 0xa0, no chevron): the bands side by side, a new row when the
                                                            next does not fit. A band wider than the dialog (the text buttons without the icon pack) is wrapped: ours */
        QSize s = layBand(w, W); if (x && x + s.width() > W) { x = 0; y += rh; rh = 0; }
        w->setGeometry(x, y, s.width(), s.height()); x += s.width(); rh = qMax(rh, s.height());
    }
    int top = y + rh, bh = chainDu(this, 0, 0, 36, 18).height(), bw = chainDu(this, 0, 0, 36, 18).width(), bottom = H - bh - 22, gx = W / 3 + 2, mid = top + (bottom - top) / 2;
    tree_->setGeometry(0, top, W / 3, bottom - top);
    for (QWidget *w : { (QWidget *)grid_, (QWidget *)gcode_, (QWidget *)empty_ }) w->setGeometry(gx, top, W - gx, mid - top);
    help_->setGeometry(gx, mid, W - gx, bottom - mid);
    for (int k = 3, r = W - 11; k >= 0; k--, r -= bw + 11) btn_[k]->setGeometry(r - bw, H - bh - 11, bw, bh);
    msg_->setGeometry(6, H - bh - 11, W - 4 * (bw + 11) - 20, bh);
    grid_->header()->resizeSection(0, (W - gx) / 2);
    grip_->move(W - grip_->width(), H - grip_->height()); grip_->raise();
}
/* the change, then the panes rebuilt after the signal that caused it returned (a pane's own widget may be the sender) */
void ProbeDialog::run(const std::function<void()> &fn) {
    if (withGL) withGL(fn); else fn();
    QTimer::singleShot(0, this, [this] { refresh(); emit changed(); });
}
/* a toolbar / menu command. Undo, cut, copy, paste go to the edit box with the focus first (FUN_18000e510 EM_UNDO, FUN_18000e340 ..) */
void ProbeDialog::command(int id) {
    QWidget *f = QApplication::focusWidget();
    if (auto *e = qobject_cast<QLineEdit *>(f); e && isAncestorOf(e)) {
        if (id == 32783 && e->isUndoAvailable()) { e->undo(); return; }
        if (id == 32785) { e->cut(); return; } if (id == 32786) { e->copy(); return; } if (id == 32787) { e->paste(); return; }
    }
    if (f == gcode_ && gcode_->isVisible()) {
        if (id == 32783 && gcode_->document()->isUndoAvailable()) { gcode_->undo(); return; }
        if (id == 32785) { gcode_->cut(); return; } if (id == 32786) { gcode_->copy(); return; } if (id == 32787) { gcode_->paste(); return; }
    }
    commitGcode();
    if (id == 2208) { if (tree_->currentItem()) tree_->editItem(tree_->currentItem(), 0); return; }
    run([id] { pd_cmd(id); });
}
/* the default context menu (PP_pvwProgViewer 0x1800630c0), its captions = PP_resResources_EN strings; its first item, bold, is the double click's */
void ProbeDialog::treeMenu(const QPoint &p) {
    QMenu m(this);
    auto add = [this](QMenu *w, int id, int s) { QAction *a = w->addAction(str(s)); a->setEnabled(pd_cmd_enabled(id)); connect(a, &QAction::triggered, this, [this, id] { command(id); }); return a; };
    m.setDefaultAction(add(&m, 2200, 3042)); m.addSeparator();
    add(&m, 2201, 3018); add(&m, 2202, 3017); add(&m, 2203, 3021);
    QMenu *ps = m.addMenu(str(3025)); add(ps, 2204, 3023); add(ps, 2206, 3024); add(ps, 2205, 3022); m.addSeparator();
    add(&m, 2207, 3019); add(&m, 2208, 3026);
    QMenu *sa = m.addMenu(str(3028)); add(sa, 2210, 3041); sa->addSeparator();
    static const struct { uint t; int s; } ty[] = { { 0x12010000, 3040 }, { 0, 0 }, { 0x10010000, 3037 }, { 0x10020000, 3034 }, { 0x10030000, 3033 }, { 0x10040000, 3036 }, { 0x10050000, 3031 }, { 0x10060000, 3032 },
        { 0x10070000, 3039 }, { 0x10080000, 3035 }, { 0x100B0000, 3038 }, { 0x11010000, 3125 }, { 0x11020000, 3144 }, { 0x11030000, 3029 }, { 0x11040000, 3030 }, { 0x12050000, 3139 }, { 0x120A0000, 3140 },
        { 0x120B0000, 3141 }, { 0x14000000, 3142 }, { 0x12060000, 3143 }, { 0x16000000, 3127 }, { 0x16020000, 3128 }, { 0x16010000, 3129 }, { 0x16030000, 3130 }, { 0x16040000, 3131 }, { 0x120F0000, 3145 },
        { 0x16050000, 3146 }, { 0x12100000, 3147 } };
    for (auto &t : ty) {
        if (!t.t) { sa->addSeparator(); continue; }
        bool have = false; for (int r = 0; r < pd_row_count(); r++) have |= pd_row_type(r) == t.t;
        if (!have) continue;
        uint tt = t.t; QAction *a = sa->addAction(str(t.s)); connect(a, &QAction::triggered, this, [this, tt] { run([tt] { pd_select_type(tt); }); });
    }
    m.exec(tree_->viewport()->mapToGlobal(p));
}
void ProbeDialog::commitGcode() {
    if (!gcode_->isVisible() || !gcode_->document()->isModified()) return;
    gcode_->document()->setModified(false);
    QByteArray t = gcode_->toPlainText().replace("\n", "\r\n").toUtf8(); auto fn = [t] { pd_gcode_set(t.constData()); };
    if (withGL) withGL(fn); else fn();
}
void ProbeDialog::refresh() {
    if (!show_probedlg) return;
    filling_ = true;
    int sy = tree_->verticalScrollBar()->value();
    tree_->clear();
    QTreeWidgetItem *parents[64] = {}, *cur = nullptr; QList<QTreeWidgetItem *> all;
    for (int r = 0; r < pd_row_count(); r++) {
        char t[400]; pd_row_text(r, t, sizeof t); int d = qMin(pd_row_depth(r), 63);
        QTreeWidgetItem *it = d > 0 && parents[d - 1] ? new QTreeWidgetItem(parents[d - 1]) : new QTreeWidgetItem(tree_);
        it->setText(0, QString::fromUtf8(t)); it->setData(0, Qt::UserRole, r); it->setData(0, Qt::UserRole + 1, (uint)pd_row_id(r)); it->setFlags(it->flags() | Qt::ItemIsEditable);
        QPixmap ic = cell("ppres_BMP_104.png", pd_icon(pd_row_type(r)), 16, 16); 
        int mk = pd_row_mark(r);                         /* the overlays of image list 3015 (FUN_180089bb0): 1 error, 3 warning */
        if (mk) {
            QPixmap ov = cell("ppres_BMP_3015.png", mk, 16, 16); if (ic.isNull()) { ic = QPixmap(16, 16); ic.fill(Qt::transparent); }
            QPainter q(&ic); if (!ov.isNull()) q.drawPixmap(0, 0, ov); else { q.setPen(Qt::NoPen); q.setBrush(mk == 1 ? QColor(200, 0, 0) : QColor(230, 180, 0)); q.drawEllipse(8, 8, 7, 7); }
            char tip[1500]; pd_row_tip(r, tip, sizeof tip); it->setToolTip(0, QString::fromUtf8(tip)); }
        if (!ic.isNull()) it->setIcon(0, ic);
        parents[d] = it; all << it; if (r == pd_sel) cur = it;
    }
    tree_->expandAll();
    for (QTreeWidgetItem *it : all) if (folded_.contains(it->data(0, Qt::UserRole + 1).toUInt())) it->setExpanded(false);
    if (cur) tree_->setCurrentItem(cur);
    for (int r = 0; r < all.size(); r++) all[r]->setSelected(pd_row_selected(r));
    tree_->verticalScrollBar()->setValue(sy); if (cur) tree_->scrollToItem(cur);
    for (auto i = tb_.begin(); i != tb_.end(); ++i) i.value()->setEnabled(pd_cmd_enabled(i.key()));
    msg_->setText(QString::fromUtf8(cam_msg)); msg_->setToolTip(msg_->text());
    filling_ = false;
    fillGrid();
}
void ProbeDialog::fillGrid() {
    bool gc = pd_gcode_sel(); int n = gc ? 0 : pd_prop_count();
    gcode_->setVisible(gc); grid_->setVisible(!gc && n > 0); empty_->setVisible(!gc && n == 0);
    if (gc) { gcode_->setPlainText(QString::fromUtf8(pd_gcode_text()).replace("\r\n", "\n")); gcode_->document()->setModified(false); }
    if (!gc && !n) empty_->setText(pd_sel_count() ? str(32010) : str(3078).replace("\\n", "\n"));
    grid_->fill();
}
