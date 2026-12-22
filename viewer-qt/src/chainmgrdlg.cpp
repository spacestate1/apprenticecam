#include "chainmgrdlg.h"
#include "bpdlg.h"
#include "icons.h"
#include <QTreeWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QMenu>
#include <QTimer>
#include <QKeyEvent>
#include <QDropEvent>
#include <QApplication>
#include <QPainter>
#include <QFrame>
#include <QGroupBox>
#include "core_ui/core_ui.h"

extern bool g_qt_scripting;

/* the tree's image list (FUN_1802040e0): bitmap 189 then ImageList_AddMasked(.., 0xffffff) of these - 0 chain, 1 chain selected,
   2 / 3 solid chain, 4 / 5 edge, 6 / 7 face, 8..11 loops, 12 / 13 empty, 14 the insert arrow */
static const int IMG[15] = { 189, 5527, 25030, 25031, 669, 5528, 671, 5529, 673, 5530, 675, 5531, 25050, 5533, 1067 };
static QIcon treeIcon(int i) {
    static QIcon cache[15]; static bool done[15];
    if (i < 0 || i > 14) return QIcon();
    if (!done[i]) {
        done[i] = true;
        QString nm = QString("#file:mccoreres_BMP_%1.png").arg(IMG[i]);
        if (Icons::hasImage(nm)) {
            QImage im = Icons::image(nm).toImage().convertToFormat(QImage::Format_ARGB32);
            if (im.width() > 16) im = im.copy(0, 0, 16, im.height());   /* 189 is a strip: its first 16 px image */
            for (int y = 0; y < im.height(); y++) for (int x = 0; x < im.width(); x++) if ((im.pixel(x, y) & 0xffffff) == 0xffffff) im.setPixel(x, y, 0);   /* mask 0xffffff */
            cache[i] = QIcon(QPixmap::fromImage(im));
        }
    }
    return cache[i];
}

/* TVN_BEGINDRAG / drop (FUN_180205d20 / FUN_180207170): the core moves the selected rows; Insert / Delete keys (TVN_KEYDOWN FUN_180207120) */
class CmTree : public QTreeWidget {
public:
    std::function<void(int, int)> onDrop; std::function<void(int)> onKey;
    explicit CmTree(QWidget *p) : QTreeWidget(p) {}
    bool busy() const { return state() != QAbstractItemView::NoState; }
protected:
    void dropEvent(QDropEvent *e) override {
        QTreeWidgetItem *t = itemAt(e->position().toPoint());
        if (t && onDrop) { QRect r = visualItemRect(t); onDrop(indexOfTopLevelItem(t), e->position().toPoint().y() > r.center().y()); }
        e->setDropAction(Qt::IgnoreAction); e->accept();
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Insert && onKey) { onKey(10); return; }
        if (e->key() == Qt::Key_Delete && onKey) { onKey(15); return; }
        QTreeWidget::keyPressEvent(e);
    }
};

ChainMgrDlg::ChainMgrDlg(QWidget *parent) : FloatDlg("Chain Manager", parent) {
    setObjectName("chainMgr");
    /* template 2665: 168 x 141 dialog units; the Sync Mode static 2992 / combo 886 hidden (op_is_synced NULL: the tree and the buttons move
       up by tree top - combo top = 16 du) */
    const int up = 16;
    setBodySize(chainDu(this, 0, 0, 168, 141 - up).size());
    bp_widget_font(this);
    auto *tw = new CmTree(body()); tree_ = tw;
    tw->setObjectName("cm25475"); tw->setGeometry(chainDu(this, 5, 20 - up, 116, 96));
    tw->setHeaderHidden(true); tw->setRootIsDecorated(false); tw->setSelectionMode(QAbstractItemView::NoSelection);
    tw->setDragDropMode(QAbstractItemView::DragDrop); tw->setDragEnabled(true); tw->setAcceptDrops(true); tw->setDropIndicatorShown(true);
    tw->setContextMenuPolicy(Qt::CustomContextMenu); tw->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tw->onDrop = [this](int row, int after) { run([row, after] { cm_drop(row, after); }); };
    tw->onKey = [this](int id) { char tip[200]; if (cm_menu_live(id, tip, sizeof tip)) run([id] { cm_cmd(id); }); };
    connect(tw, &QTreeWidget::itemPressed, this, [this](QTreeWidgetItem *it) {
        if (filling_ || QApplication::mouseButtons() & Qt::RightButton) return;
        int row = tree_->indexOfTopLevelItem(it); Qt::KeyboardModifiers m = QApplication::keyboardModifiers();
        int mods = (m & Qt::ControlModifier ? 1 : 0) | (m & Qt::ShiftModifier ? 2 : 0);
        run([row, mods] { cm_click(row, mods); });
    });
    connect(tw, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QTreeWidgetItem *it = tree_->itemAt(p);   /* the item under the cursor becomes the selection first (TVM_HITTEST) */
        if (it && !(it->data(0, Qt::UserRole + 1).toInt())) { int row = tree_->indexOfTopLevelItem(it); if (withGL) withGL([row] { cm_click(row, 0); }); else cm_click(row, 0); refresh(); }
        menuAt(tree_->viewport()->mapToGlobal(p));
    });
    connect(tw, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it) {   /* TVN_ENDLABELEDIT FUN_180206890 */
        if (filling_) return;
        int row = tree_->indexOfTopLevelItem(it); QByteArray t = it->text(0).toUtf8();
        run([row, t] { cm_rename(row, t.constData()); });
    });
    struct B { int id, bmp, x, y, w, h; const char *tip; };
    static const B bs[] = { { 25384, 5545, 130, 20, 30, 16, "Select item from graphics screen" }, { 25229, 1068, 137, 43, 16, 16, "Move insert arrow up one item" },
                            { 25226, 1069, 137, 59, 16, 16, "Move insert arrow down one item" }, { 25228, 1114, 137, 75, 16, 16, "Position insert arrow after item" },
                            { 25227, 1113, 137, 91, 16, 16, "Scroll window so insert arrow is visible" } };   /* mccoreres 25532-25536 (& dropped) */
    for (const B &b : bs) {
        auto *pb = new QPushButton(body()); pb->setObjectName(QString("cm%1").arg(b.id)); pb->setGeometry(chainDu(this, b.x, b.y - up, b.w, b.h)); pb->setToolTip(b.tip);
        QString nm = QString("#file:mccoreres_BMPK_%1.png").arg(b.bmp); if (!Icons::hasImage(nm)) nm = QString("#file:mccoreres_BMP_%1.png").arg(b.bmp);
        if (Icons::hasImage(nm)) { QPixmap px = Icons::image(nm); pb->setIcon(QIcon(px)); pb->setIconSize(px.size()); }
        int id = b.id;
        connect(pb, &QPushButton::clicked, this, [this, id] { run([id] { cm_cmd(id); }); if (id == 25227 && tree_) tree_->scrollToItem(tree_->topLevelItem(cm_arrow_row())); });
    }
    auto *ok = new QPushButton("&Ok", body()); ok->setObjectName("cm1"); ok->setGeometry(chainDu(this, 85, 119 - up, 36, 18)); ok->setDefault(true);
    connect(ok, &QPushButton::clicked, this, [this] { run([] { cm_cmd(1); }); });
    auto *help = new QPushButton("&Help", body()); help->setObjectName("cm9"); help->setGeometry(chainDu(this, 126, 119 - up, 36, 18));
    help->setEnabled(false); help->setToolTip("Help: MCDialog's help topic - NOT PORTED");
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { cm_cmd(2); }); });   /* WM_CLOSE FUN_180205fc0 */
    hide();
}
void ChainMgrDlg::run(const std::function<void()> &fn) {
    QTimer::singleShot(0, this, [this, fn] { if (withGL) withGL(fn); else fn(); emit changed(); });
}
void ChainMgrDlg::menuAt(const QPoint &global) {
    QMenu m(this);
    for (int k = 0; k < CM_NMENU; k++) {
        int id = CM_MENU[k];
        if (!id) { m.addSeparator(); continue; }
        char tip[200]; int live = cm_menu_live(id, tip, sizeof tip);
        QAction *a = m.addAction(QString::fromUtf8(cm_menu_text(id)));
        a->setEnabled(live != 0); if (tip[0]) a->setToolTip(QString::fromUtf8(tip));
        connect(a, &QAction::triggered, this, [this, id] {
            if (id == 24) {   /* Rename: TVM_EDITLABEL on the first selected item */
                int r = cm_first_sel(); QTreeWidgetItem *it = r >= 0 ? tree_->topLevelItem(r) : nullptr;
                if (it) { filling_ = true; it->setFlags(it->flags() | Qt::ItemIsEditable); filling_ = false; tree_->editItem(it); }
                return;
            }
            run([id] { cm_cmd(id); });
        });
    }
    m.setToolTipsVisible(true);
    m.exec(global);
}
void ChainMgrDlg::refresh() {
    if (static_cast<CmTree *>(tree_)->busy()) return;   /* editing a label / dragging */
    CmRow r[1100]; int n = cm_rows(r, 1100);
    QByteArray sig((const char *)r, (int)sizeof(CmRow) * n);
    if (sig == sig_) return;                                    /* the per-frame sync: rebuilt only when the rows change */
    sig_ = sig;
    filling_ = true;
    tree_->clear();
    for (int i = 0; i < n; i++) {
        auto *it = new QTreeWidgetItem(tree_);
        it->setText(0, QString::fromUtf8(r[i].text)); it->setIcon(0, treeIcon(r[i].image));
        it->setData(0, Qt::UserRole + 1, r[i].arrow);
        Qt::ItemFlags f = Qt::ItemIsEnabled; if (!r[i].arrow) f |= Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
        it->setFlags(f);
        if (r[i].sel) { it->setBackground(0, palette().highlight()); it->setForeground(0, palette().highlightedText()); }
    }
    filling_ = false;
}

void syncChainMgr(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after) {
    static ChainMgrDlg *d = nullptr;
    if (g_qt_scripting) return;
    if (!d) {
        d = new ChainMgrDlg(parent); d->withGL = withGL;
        QObject::connect(d, &ChainMgrDlg::changed, parent, [after] { if (after) after(); });
    }
    if (cm_idle()) {
        bool fresh = !d->isVisible();
        d->refresh();
        if (fresh) { d->adjustSize(); place_mc_dialog(d); d->show(); d->raise(); }   /* OnInitDialog -> MCDialog::OnInitDialog's place (UI-1b) */
    } else if (d->isVisible()) d->hide();
}

/* ------------------------------------------------------------------------------------------------ the Start point mover 1072 */
ChainStPtDlg::ChainStPtDlg(QWidget *parent) : FloatDlg("Chaining", parent) {
    setObjectName("chainStPt");
    setBodySize(chainDu(this, 0, 0, 143, 145).size());
    bp_widget_font(this);
    /* the two group boxes (BS_GROUPBOX 0x50000007): "Start" 31,11 80 x 36, "End" 31,73 80 x 36 (the template's trailing blanks dropped) */
    struct G { const char *t; int x, y, w, h; };
    static const G gs[] = { { "Start", 31, 11, 80, 36 }, { "End", 31, 73, 80, 36 } };
    for (const G &g : gs) { auto *f = new QGroupBox(QString::fromUtf8(g.t), body()); f->setGeometry(chainDu(this, g.x, g.y, g.w, g.h)); f->lower(); }
    /* OnInitDialog FUN_180214570: bitmaps 1071 (backward) / 1070 (forward) / 5705 (dynamic) by BM_SETIMAGE; tooltips 327 / 329 / 331 / 332 / 333 */
    struct B { int id, bmp, x, y, w, h; const char *tip; };
    static const B bs[] = { { 795, 1071, 36, 26, 30, 16, "Move start backward" }, { 799, 1070, 77, 26, 30, 16, "Move start forward" },
                            { 803, 5705, 56, 53, 30, 16, "Move dynamic" }, { 807, 1071, 36, 87, 30, 16, "Move end backward" },
                            { 809, 1070, 76, 87, 30, 16, "Move end forward" } };
    for (const B &b : bs) {
        auto *pb = new QPushButton(body()); pb->setObjectName(QString("csp%1").arg(b.id)); pb->setGeometry(chainDu(this, b.x, b.y, b.w, b.h)); pb->setToolTip(b.tip);
        QString nm = QString("#file:mccoreres_BMP_%1.png").arg(b.bmp);
        if (Icons::hasImage(nm)) { QPixmap px = Icons::image(nm); pb->setIcon(QIcon(px)); pb->setIconSize(px.size()); }
        if (b.id == 807) end_[0] = pb; if (b.id == 809) end_[1] = pb;
        int id = b.id;
        connect(pb, &QPushButton::clicked, this, [this, id] { run([id] { cm_sp_cmd(id); }); });
    }
    auto *ok = new QPushButton("OK", body()); ok->setObjectName("csp1"); ok->setGeometry(chainDu(this, 30, 116, 36, 18)); ok->setDefault(true);
    /* the template's OK (1) / Help (9) have empty captions: MCDialog fills them (as the Chaining dialog's, chaindlg.cpp) */
    connect(ok, &QPushButton::clicked, this, [this] { run([] { cm_sp_cmd(1); }); });
    auto *help = new QPushButton("Help", body()); help->setObjectName("csp9"); help->setGeometry(chainDu(this, 76, 116, 36, 18));
    help->setEnabled(false); help->setToolTip("Help: MCDialog's help topic - NOT PORTED");
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { cm_sp_cmd(2); }); });   /* WM_CLOSE FUN_180214220 */
    hide();
}
void ChainStPtDlg::run(const std::function<void()> &fn) {
    QTimer::singleShot(0, this, [this, fn] { if (withGL) withGL(fn); else fn(); emit changed(); });
}
void ChainStPtDlg::refresh() {
    bool closed = cm_sp_closed() != 0;                 /* FUN_180214ba0: header +0xa1 set -> 807 / 809 disabled */
    for (auto *b : end_) if (b) b->setEnabled(!closed);
    body()->setEnabled(!cm_sp_dyn_on());               /* AfxSuspendWindow while Move dynamic runs */
}
void syncChainStPt(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after) {
    static ChainStPtDlg *d = nullptr;
    if (g_qt_scripting) return;
    if (!d) {
        d = new ChainStPtDlg(parent); d->withGL = withGL;
        QObject::connect(d, &ChainStPtDlg::changed, parent, [after] { if (after) after(); });
    }
    if (cm_sp_on()) {
        bool fresh = !d->isVisible();
        d->refresh();
        if (fresh) { d->adjustSize(); place_mc_dialog(d); d->show(); d->raise(); }   /* OnInitDialog -> MCDialog::OnInitDialog's place (UI-1b) */
    } else if (d->isVisible()) d->hide();
}
/* ------------------------------------------------------------------------------------------------ Preview Chains Colors 25672 */
/* uictrls UIColorPickerBrushButton (owner-drawn FUN_180005e20): the rect inset 2 px filled with Mastercam colour IDX, a COLOR_BTNFACE frame
   inset 1 px, black when it is the bar's current index (+0x138), blue (COLORREF 0xff0000) while hovered (WM_MOUSEMOVE / WM_MOUSELEAVE) */
class HcdSwatch : public QWidget {
public:
    HcdSwatch(int idx, QWidget *p) : QWidget(p), idx_(idx) { setAttribute(Qt::WA_Hover); setObjectName(QString("hcdc%1").arg(idx)); }
    std::function<void(int)> picked;
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter g(this); QRect r = rect();
        float c[3]; mc_col(idx_, c);
        g.fillRect(r.adjusted(2, 2, -2, -2), QColor((int)(c[0] * 255), (int)(c[1] * 255), (int)(c[2] * 255)));
        g.setPen(palette().color(QPalette::Button)); g.drawRect(r.adjusted(1, 1, -2, -2));   /* FrameRect: 1 px inside */
        if (hcd_pop_sel == idx_) { g.setPen(Qt::black); g.drawRect(r.adjusted(0, 0, -1, -1)); }
        if (underMouse()) { g.setPen(QColor(0, 0, 255)); g.drawRect(r.adjusted(0, 0, -1, -1)); }
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
    void mouseReleaseEvent(QMouseEvent *) override { if (picked) picked(idx_); }
private:
    int idx_;
};
/* uictrls UIColorPickerBar (template 7025 "", 108 x 40 du): swatches 7000..7015 (colours 0..15, two rows of 8), 7017 "More..." */
class HcdPopup : public QFrame {
public:
    explicit HcdPopup(QWidget *p) : QFrame(p, Qt::Popup) {
        setObjectName("hcdPopup"); setFrameShape(QFrame::Box);
        bp_widget_font(this);
        resize(chainDu(this, 0, 0, 108, 40).size());
        static const int X[8] = { 4, 17, 30, 42, 55, 68, 81, 94 };
        for (int i = 0; i < 16; i++) {
            auto *s = new HcdSwatch(i, this); s->setGeometry(chainDu(this, X[i % 8], i < 8 ? 2 : 14, 10, 10));
            s->picked = [this](int c) { done_ = true; hide(); if (act) act([c] { hcd_pop_color(c); }); };
        }
        auto *m = new QPushButton("More...", this); m->setObjectName("hcd7017"); m->setGeometry(chainDu(this, 0, 27, 107, 11));
        connect(m, &QPushButton::clicked, this, [this] { done_ = true; hide(); if (act) act([] { hcd_pop_more(); }); });
    }
    void open(const QWidget *btn) {
        done_ = false;
        QPoint br = btn->mapToGlobal(QPoint(btn->width(), btn->height()));   /* OnInitDialog: right edges aligned, top = the button's bottom + 2 */
        move(br.x() - width(), br.y() + 2);
        show();
    }
    std::function<void(const std::function<void()> &)> act;
protected:
    void hideEvent(QHideEvent *) override { if (!done_ && act) { done_ = true; act([] { hcd_pop_cancel(); }); } }
private:
    bool done_ = false;
};
static const int HCD_IDS[4] = { 3444, 3445, 3446, 3447 };
static const int HCD_Y[4] = { 10, 29, 48, 67 };   /* the buttons' rows; the statics 3448 / 3450 / 3449 / 3451 sit 3 du lower */
HstColorsDlg::HstColorsDlg(QWidget *parent) : FloatDlg("Preview Chains Colors", parent) {
    setObjectName("hstColors");
    setBodySize(chainDu(this, 0, 0, 145, 117).size());
    bp_widget_font(this);
    for (int i = 0; i < 4; i++) {
        int id = HCD_IDS[i];
        auto *l = new QLabel(QString::fromUtf8(hcd_label(id)), body()); l->setGeometry(chainDu(this, 7, HCD_Y[i] + 3, 89, 8));
        auto *b = new QPushButton(body()); b->setObjectName(QString("hcd%1").arg(id)); b->setGeometry(chainDu(this, 100, HCD_Y[i], 36, 14));
        connect(b, &QPushButton::clicked, this, [this, id] { run([id] { hcd_pick(id); }); });
        pick_[i] = b;
    }
    struct B { int id, x; const char *t; };
    static const B bs[] = { { 1, 20, "&OK" }, { 2, 60, "&Cancel" }, { 9, 100, "&Help" } };
    for (const B &bb : bs) {
        auto *b = new QPushButton(bb.t, body()); b->setObjectName(QString("hcd%1").arg(bb.id)); b->setGeometry(chainDu(this, bb.x, 91, 36, 18));
        int id = bb.id;
        if (id == 9) { b->setEnabled(false); b->setToolTip("Help: MCDialog's help topic - NOT PORTED"); continue; }
        if (id == 1) b->setDefault(true);
        connect(b, &QPushButton::clicked, this, [this, id] { run([id] { if (id == 1) hcd_ok(); else hcd_cancel(); }); });
    }
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { hcd_cancel(); }); });
    hide();
}
void HstColorsDlg::run(const std::function<void()> &fn) {
    QTimer::singleShot(0, this, [this, fn] { if (withGL) withGL(fn); else fn(); emit changed(); });
}
void HstColorsDlg::refresh() {
    if (!pop_) { pop_ = new HcdPopup(this); pop_->act = [this](const std::function<void()> &fn) { run(fn); }; }
    if (hcd_pop && !pop_->isVisible()) for (int i = 0; i < 4; i++) if (HCD_IDS[i] == hcd_pop) pop_->open(pick_[i]);
    if (!hcd_pop && pop_->isVisible()) pop_->hide();
    for (int i = 0; i < 4; i++) {
        float c[3]; mc_col(hcd_value(HCD_IDS[i]), c);
        pick_[i]->setStyleSheet(QString("background: rgb(%1,%2,%3); border: 1px solid rgb(120,120,120);").arg((int)(c[0] * 255)).arg((int)(c[1] * 255)).arg((int)(c[2] * 255)));
    }
}
void syncHstColors(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after) {
    static HstColorsDlg *d = nullptr;
    if (g_qt_scripting) return;
    if (!d) {
        d = new HstColorsDlg(parent); d->withGL = withGL;
        QObject::connect(d, &HstColorsDlg::changed, parent, [after] { if (after) after(); });
    }
    if (hcd_open) {
        if (!d->isVisible()) { d->adjustSize(); place_mc_dialog(d); d->show(); }   /* CHST2DChnColorsDlg OnInitDialog FUN_1802d0350 (mcmill) -> MCDialog::OnInitDialog's place (UI-1b) */
        d->refresh();                                    /* (after the move: the drop-down is placed under its button) */
        if (!cdlg_open) d->raise();
    } else if (d->isVisible()) d->hide();
}
