#include "vfoptsdlg.h"
#include "bpdlg.h"
#include "icons.h"
#include <QTabWidget>
#include <QTreeWidget>
#include <QHeaderView>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QRadioButton>
#include <QComboBox>
#include <QGroupBox>
#include <QFileDialog>
#include <cstdio>

/* the sheet (dialog 10455, 388 x 387): the tab control in the frame static 10583 (UBVSOptionsSheet OnInit FUN_180a1e0c0), then OK / Cancel /
   Help (IDOK -> FUN_180a1e280: each page's OK; Help: NOT PORTED). The pages are their templates; their own OK / Cancel / Help are not shown
   (only the sheet's, as the video at 31:45). */
VfOptionsDialog::VfOptionsDialog(QWidget *parent) : FloatDlg("Backplot/Verify Options", parent) {
    setObjectName("vfOptions");
    setBodySize(chainDu(this, 0, 0, 388, 387).size());
    QWidget *b = body();
    for (const BsCtl *c = VFO_10455; c->text; c++) {
        QRect r = chainDu(this, c->x, c->y, c->w, c->h);
        if (c->id == 10583) {
            tabs_ = new QTabWidget(b); tabs_->setGeometry(r);
            for (int pg = 0; pg < 2; pg++) { auto *w = new QWidget; tabs_->addTab(w, pg ? "Fixtures" : "Stock"); build(w, pg ? VFO_25616 : VFO_25615, pg); }
            connect(tabs_, &QTabWidget::currentChanged, this, [this](int i) { if (!filling_) { vfo_page = i; emit changed(); } });
            continue;
        }
        auto *p = new QPushButton(c->text, b); p->setGeometry(r);
        if (c->id == 1) connect(p, &QPushButton::clicked, this, [this] { vfo_ok(); emit changed(); });
        else if (c->id == 2) connect(p, &QPushButton::clicked, this, [this] { vfo_cancel(); emit changed(); });
        else p->setEnabled(false);
    }
    connect(this, &FloatDlg::closeClicked, this, [this] { vfo_cancel(); emit changed(); });
    bp_widget_font(this);
}
void VfOptionsDialog::build(QWidget *page, const BsCtl *tpl, int pg) {
    for (const BsCtl *c = tpl; c->text; c++) {
        QRect r = chainDu(this, c->x, c->y, c->w, c->h); unsigned id = c->id; QWidget *w = nullptr;
        switch (c->cls) {
        case 0: { auto *l = new QLabel(c->text, page); l->setGeometry(r.adjusted(0, 0, 10, 4)); w = l; break; }
        case 8: { auto *g = new QGroupBox(c->text, page); g->setGeometry(r); g->lower(); break; }
        case 5: { auto *k = new QRadioButton(c->text, page); k->setGeometry(r); k->setAutoExclusive(false); w = k;
                  connect(k, &QRadioButton::clicked, this, [this, id, pg] { vfo_page = pg; vfo_click(id); emit changed(); }); break; }
        case 9: { auto *k = new QCheckBox(c->text, page); k->setGeometry(r); w = k;
                  connect(k, &QCheckBox::clicked, this, [this, id, pg] { vfo_page = pg; vfo_click(id); emit changed(); }); break; }
        case 2: { auto *e = new QLineEdit(page); e->setGeometry(r); w = e;
                  connect(e, &QLineEdit::editingFinished, this, [this, id, pg] { vfo_page = pg; editDone(id); }); break; }
        case 6: { sm_ = new QComboBox(page); sm_->setGeometry(r.x(), r.y(), r.width(), chainDu(this, 0, 0, 1, 14).height()); w = sm_;
                  connect(sm_, QOverload<int>::of(&QComboBox::activated), this, [this](int k) { vfo_sm_select(k); emit changed(); }); break; }
        case 7: { list_ = new QTreeWidget(page); list_->setGeometry(r); w = list_;   /* LVS_EX 0x5: grid lines + check boxes; columns string 110 "Number", 10485 "Name" */
                  list_->setColumnCount(2); list_->setHeaderLabels({ "Number", "Name" }); list_->setRootIsDecorated(false); list_->header()->setStretchLastSection(true);
                  list_->setToolTip("Verify draws the surfaces, solids and meshes on the checked levels as fixtures (not blanked, no Boolean tool\n"
                                    "solids, not blanked solids). Surfaces are faceted at the workpiece tolerance as Mastercam (make_surf_polygons);\n"
                                    "solids keep the display's facets (ours: Mastercam uses the Parasolid kernel). The fixtures are kept\n"
                                    "for this session only: they are not saved in the part (SIM-FIX2).");
                  connect(list_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int col) {
                      if (filling_ || col) return; vff_row_check(list_->indexOfTopLevelItem(it), it->checkState(0) == Qt::Checked); emit changed(); }); break; }
        case 1: { auto *p = new QPushButton(c->text, page); p->setGeometry(r); w = p;
                  if (id == 255 || id == 10586) { QPixmap pm = Icons::image("#file:mccoreres_BMP_3700.png"); if (!pm.isNull()) p->setIcon(QIcon(pm)); else p->setText("Select"); }   /* bitmap 0xe74 */
                  if (id == 510 || id == 10589) connect(p, &QPushButton::clicked, this, [this, id, pg] {   /* Browse... (get_filename, stl_prefix / stl_suffix) */
                      vfo_page = pg; QString f = QFileDialog::getOpenFileName(this, "Select STL file", QString(), "STL files (*.stl);;All files (*)");
                      if (!f.isEmpty()) { vfo_edit_set(id == 510 ? 509 : 10588, f.toUtf8().constData()); emit changed(); } });
                  else connect(p, &QPushButton::clicked, this, [this, id, pg] { vfo_page = pg; vfo_click(id); emit changed(); });
                  break; }
        }
        if (w) ctl_[pg].insert(id, w);
    }
}
void VfOptionsDialog::editDone(unsigned id) {
    auto *e = qobject_cast<QLineEdit *>(ctl_[vfo_page].value(id)); if (!e || filling_) return;
    vfo_edit_set(id, e->text().toUtf8().constData());   /* not accepted: the value as it was (refresh) */
    emit changed();
}
void VfOptionsDialog::refresh() {
    filling_ = true;
    int page = vfo_page;
    if (tabs_->currentIndex() != page) tabs_->setCurrentIndex(page);
    for (int pg = 0; pg < 2; pg++) {
        vfo_page = pg;
        for (auto it = ctl_[pg].begin(); it != ctl_[pg].end(); ++it) {
            unsigned id = it.key(); QWidget *w = it.value();
            w->setEnabled(vfo_en(id));
            if (auto *k = qobject_cast<QAbstractButton *>(w)) { if (k->isCheckable()) k->setChecked(vfo_checked(id)); }
            else if (auto *e = qobject_cast<QLineEdit *>(w)) { if (!e->hasFocus()) { char t[300]; vfo_edit_text(id, t, sizeof t); e->setText(QString::fromUtf8(t)); } }
        }
    }
    vfo_page = page;
    if (sm_) { sm_->clear(); for (int k = 0; k < vfs.nsm; k++) { char t[200]; vfo_sm_label(k, t, sizeof t); sm_->addItem(QString::fromUtf8(t)); }
        int cur = vfo_sm_cur(); if (cur >= 0) sm_->setCurrentIndex(cur); }
    if (list_) {
        if (list_->topLevelItemCount() != vff.nrows) { list_->clear(); for (int k = 0; k < vff.nrows; k++) new QTreeWidgetItem(list_); }
        for (int k = 0; k < vff.nrows; k++) { QTreeWidgetItem *it = list_->topLevelItem(k);
            it->setText(0, QString::number(vff.rows[k].level)); it->setText(1, QString::fromUtf8(vff.rows[k].name));
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable); it->setCheckState(0, vff.rows[k].checked ? Qt::Checked : Qt::Unchecked); }
    }
    filling_ = false;
}
void VfOptionsDialog::dump() const { printf("    vfoptsdlg %s tab %d\n", isVisible() ? "shown" : "hidden", tabs_ ? tabs_->currentIndex() : -1); }
