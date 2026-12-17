/* drillpmdlg.cpp - the Drill Point Manager (mcmillres dialog 2074 "Drill Point Manager", 177 x 183 dialog units; mcmill CDrillPtMgr,
   message map 0x1803151b0). Controls from the template: tree 25475 (5, 9, 117, 103), the bitmap buttons 1140 (130, 7, 30, 16),
   25229 / 25226 / 25228 / 25227 (137, 30 / 46 / 62 / 78, 16 x 16), "    Sort state:" 579, 575 text, Re-Sort 576, 577 text, OK 1,
   Help 9. Button images (FUN_1800855a0, transparent 0xc0c0c0): 1140 bitmap 0x984, then 0xfb / 0xfd / 0xff / 0x101 in the members'
   order (which member is which control: NOT DECODED, the template order assumed); tooltips (FUN_180085a70): 1140 25532 "Select item
   from graphics screen", 25229 25536 "Move insert arrow up one item", 25226 25533 "Move insert arrow down one item", 25228 25535
   "Position insert arrow after item", 25227 25534 "Scroll window so insert arrow is visible". The tree's image list (FUN_180085370:
   bitmaps 0xb1c / 0xb1d / 0xb1e ..) is not drawn here: the arrow row shows "->". The context menu: FUN_180085770 (core_ui
   dpm_menu_text / dpm_menu_enabled). Help: greyed. */
#include "drillpmdlg.h"
#include "icons.h"
#include "textfit.h"
#include <QTreeWidget>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QMenu>
#include <QTimer>
#include <cstdio>

static void dpm_font(QWidget *w) { QFont f = TextFit::dialogFont(w->font()); w->setFont(f); for (QWidget *c : w->findChildren<QWidget *>()) c->setFont(f); }

DrillPtMgrDialog::DrillPtMgrDialog(QWidget *parent) : FloatDlg("Drill Point Manager", parent) {
    setBodySize(chainDu(this, 0, 0, 177, 183).size());
    QWidget *b = body();
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    tree_ = new QTreeWidget(b); tree_->setGeometry(R(5, 9, 117, 103)); tree_->setHeaderHidden(true); tree_->setRootIsDecorated(false);
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *it, int) { if (filling_) return; dpm_select(tree_->indexOfTopLevelItem(it)); emit changed(); });
    connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int) {   /* the label edit ended (FUN_180086aa0) */
        if (filling_) return; dpm_rename(tree_->indexOfTopLevelItem(it), it->text(0).toUtf8().constData()); it->setFlags(it->flags() & ~Qt::ItemIsEditable); QTimer::singleShot(0, this, [this] { refresh(); }); });
    connect(tree_, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {   /* WM_CONTEXTMENU FUN_1800867f0 */
        if (QTreeWidgetItem *it = tree_->itemAt(p)) dpm_select(tree_->indexOfTopLevelItem(it));
        menu(tree_->viewport()->mapToGlobal(p)); });
    struct B { int id, x, y, w, h, img; const char *tip, *txt; };
    static const B BS[5] = { { 1140, 130, 7, 30, 16, 0x984, "Select item from graphics screen", "Pick" },
                             { 25229, 137, 30, 16, 16, 0xfb, "Move insert arrow up one item", "^" },
                             { 25226, 137, 46, 16, 16, 0xfd, "Move insert arrow down one item", "v" },
                             { 25228, 137, 62, 16, 16, 0xff, "Position insert arrow after item", ">" },
                             { 25227, 137, 78, 16, 16, 0x101, "Scroll window so insert arrow is visible", "->" } };
    for (const B &d : BS) {
        auto *p = new QPushButton(b); p->setGeometry(R(d.x, d.y, d.w, d.h)); p->setToolTip(d.tip);
        QString key = QString("mcmillres_BMPK_%1").arg(d.img);
        if (Icons::hasImage(key)) { QPixmap px = Icons::image(key); p->setIcon(QIcon(px)); p->setIconSize(px.size()); } else p->setText(d.txt);
        int id = d.id;
        connect(p, &QPushButton::clicked, this, [this, id] {
            if (id == 1140) dpm_pick_begin(); else if (id == 25229) dpm_arrow_up(); else if (id == 25226) dpm_arrow_down();
            else if (id == 25228) dpm_arrow_after(); else dpm_arrow_show();
            emit changed(); });
        btns_.append(p);
    }
    auto *l = new QLabel("    Sort state:", b); l->setGeometry(R(12, 123, 45, 8));
    state_ = new QLabel(b); state_->setGeometry(R(67, 122, 75, 8));
    auto *rs = new QPushButton("Re-Sort", b); rs->setGeometry(R(10, 137, 50, 16));
    connect(rs, &QPushButton::clicked, this, [this] { dpm_resort(); emit changed(); });
    btns_.append(rs);
    name_ = new QLabel(b); name_->setGeometry(R(67, 141, 75, 8));
    auto *ok = new QPushButton("OK", b); ok->setGeometry(R(97, 161, 36, 18));
    connect(ok, &QPushButton::clicked, this, [this] { dpm_close(1); emit changed(); });
    btns_.append(ok);
    auto *he = new QPushButton("Help", b); he->setGeometry(R(137, 161, 36, 18)); he->setEnabled(false);
    connect(this, &FloatDlg::closeClicked, this, [this] { dpm_close(0); emit changed(); });   /* WM_CLOSE FUN_1800867a0 */
    dpm_font(this);
}

void DrillPtMgrDialog::menu(const QPoint &global) {
    QMenu m(this);
    for (int k = 0; DPM_MENU[k] >= 0; k++) {
        int id = DPM_MENU[k];
        if (!id) { m.addSeparator(); continue; }
        QAction *a = m.addAction(dpm_menu_text(id)); a->setEnabled(dpm_menu_enabled(id) != 0);
        if (id == 21) { connect(a, &QAction::triggered, this, [this] {   /* Rename: the selected item's label edit (FUN_180087d10) */
            if (QTreeWidgetItem *it = tree_->currentItem()) { filling_ = true; it->setFlags(it->flags() | Qt::ItemIsEditable); filling_ = false; tree_->editItem(it, 0); } }); continue; }
        connect(a, &QAction::triggered, this, [this, id] { dpm_menu(id); if (id == 12) emit sortOptions(); emit changed(); });
    }
    m.exec(global);
}

void DrillPtMgrDialog::refresh() {
    filling_ = true;
    int n = dpm_rows();
    if (tree_->topLevelItemCount() != n) { tree_->clear(); for (int r = 0; r < n; r++) new QTreeWidgetItem(tree_); }
    for (int r = 0; r < n; r++) tree_->topLevelItem(r)->setText(0, dpm_row_is_arrow(r) ? QString("->") : QString::fromUtf8(dpm_row_text(r)));
    if (dpm_sel >= 0 && dpm_sel < n) { tree_->setCurrentItem(tree_->topLevelItem(dpm_sel)); tree_->scrollToItem(tree_->topLevelItem(dpm_sel)); } else tree_->setCurrentItem(nullptr);
    char on[16], nm[64]; dpm_state(on, sizeof on, nm, sizeof nm);
    state_->setText(on); name_->setText(nm);
    for (QAbstractButton *p : btns_) p->setEnabled(!dpm_busy);   /* AfxSuspendWindow while busy (+0x66ba) */
    tree_->setEnabled(!dpm_busy);
    filling_ = false;
}

void DrillPtMgrDialog::dump() {
    printf("    dpmdlg \"%s\" %s state '%s' / '%s', %d rows\n", "Drill Point Manager", isVisible() ? "shown" : "hidden",
           state_->text().toUtf8().constData(), name_->text().toUtf8().constData(), tree_->topLevelItemCount());
    for (int r = 0; r < tree_->topLevelItemCount(); r++)
        printf("    dpmdlg row %d: %s%s\n", r, tree_->topLevelItem(r)->text(0).toUtf8().constData(), tree_->currentItem() == tree_->topLevelItem(r) ? " *" : "");
}
