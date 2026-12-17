#include "probesubs.h"
#include "bpdlg.h"
#include "icons.h"
#include <QComboBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <cstring>

namespace {
/* a string of the user's PP_resResources_EN; "(id)" without it (PRB-7: no Renishaw text here) */
QString str(int id) { const char *s = pd_string(id); return s && *s ? QString::fromUtf8(s).remove('&') : QString("(%1)").arg(id); }
QPushButton *button(QWidget *b, const QString &t, int x, int y, int w, int h) { auto *q = new QPushButton(t, b); q->setGeometry(chainDu(b, x, y, w, h)); q->setAutoDefault(false); return q; }
QPushButton *bitmapButton(QWidget *b, int bmp, const char *tip, int x, int y) {          /* UIDialog::AddDefaultBitmapButtons, as in the Probing dialog */
    auto *q = button(b, "", x, y, 36, 18); QString img = QString("#file:uictrls_BMPK_%1.png").arg(bmp);
    if (Icons::hasImage(img)) { q->setIcon(Icons::icon(img, 40, 20)); q->setIconSize(QSize(40, 20)); } else q->setText(tip);
    q->setToolTip(tip); return q;
}
}

/* ---- Select probe. The list, Edit / Create / Delete, OK / Cancel are at the template's places. NOT PORTED, greyed: Import and the Advanced
   view (profile picture, calibration data). The "Use this probe" rule: OK takes the selected line */
ProbeDbDialog::ProbeDbDialog(QWidget *parent) : FloatDlg("", parent) {
    setObjectName("probedbdlg"); setBodySize(chainDu(this, 0, 0, 513, 289).size());
    QWidget *b = body();
    list_ = new QTreeWidget(b); list_->setObjectName("probedblist"); list_->setRootIsDecorated(false); list_->setGeometry(chainDu(this, 7, 7, 403, 268)); list_->setColumnCount(3);
    list_->setColumnWidth(0, list_->width() / 2); list_->setColumnWidth(1, list_->width() / 4);
    edit_ = button(b, "Edit...", 433, 20, 74, 16); create_ = button(b, "Create...", 433, 42, 74, 16); del_ = button(b, "Delete...", 433, 65, 74, 16);
    button(b, "Import...", 433, 89, 74, 16)->setEnabled(false); adv_ = button(b, "", 425, 154, 81, 16); adv_->setEnabled(false);
    auto *ok = button(b, "OK", 453, 251, 50, 14), *no = button(b, "Cancel", 453, 233, 50, 14);
    connect(list_, &QTreeWidget::itemSelectionChanged, this, [this] { if (!filling_ && list_->currentItem()) { pdb_sel = list_->indexOfTopLevelItem(list_->currentItem()); emit changed(); } });
    connect(edit_, &QPushButton::clicked, this, [this] { run([] { probeedit_open(); }); });
    connect(create_, &QPushButton::clicked, this, [this] { run([] { probeedit_create(); }); });
    connect(del_, &QPushButton::clicked, this, [this] {
        QString q = str(14028).replace("%s", QString::fromUtf8(pdb_name(pdb_sel)));
        if (QMessageBox::question(this, str(14029), q) == QMessageBox::Yes) run([] { pdb_delete(); });
    });
    connect(ok, &QPushButton::clicked, this, [this] { int a = ask(); if (a) run([a] { if (a == 1) probedb_ok(); else probedb_ok_discard(); }); });
    auto leave = [this] { int a = ask(); if (a) run([a] { if (a == 1) probedb_cancel_keep(); else probedb_cancel(); }); };
    connect(no, &QPushButton::clicked, this, leave); connect(this, &FloatDlg::closeClicked, this, leave);
    bp_widget_font(this);
}
/* the changed database: string 14023 under the title 14024, Yes 1 (keep), No 2 (as it was), Cancel 0 (back to the dialog); 1 when nothing was changed */
int ProbeDbDialog::ask() {
    if (!pdb_modified()) return 1;
    int r = QMessageBox::question(this, str(14024), str(14023), QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
    return r == QMessageBox::Yes ? 1 : r == QMessageBox::No ? 2 : 0;
}
void ProbeDbDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); QTimer::singleShot(0, this, [this] { refresh(); emit changed(); }); }
void ProbeDbDialog::refresh() {
    if (!show_probedb) return;
    setTitle(str(14022)); list_->setHeaderLabels({ str(14106), str(14107), str(14105) }); adv_->setText(str(14007));    /* (the strings are read when the Probing dialog opens) */
    filling_ = true; list_->clear();
    for (int i = 0; i < pdb_count(); i++) { char a[200], b[40], c[40]; pdb_row(i, a, sizeof a, b, sizeof b, c, sizeof c); auto *it = new QTreeWidgetItem(list_, { QString::fromUtf8(a), b, c }); if (i == pdb_sel) { list_->setCurrentItem(it); it->setSelected(true); } }
    edit_->setEnabled(!pdb_edit && pdb_count()); create_->setEnabled(!pdb_edit); del_->setEnabled(!pdb_edit && pdb_count() > 1);
    filling_ = false;
}

/* ---- Edit Probe: the property grid (template x 208); its picture and help pane are NOT PORTED */
ProbeEditDialog::ProbeEditDialog(QWidget *parent) : FloatDlg("", parent) {
    setObjectName("probeeditdlg"); setBodySize(chainDu(this, 0, 0, 484, 265).size());
    QWidget *b = body(); grid_ = new QTreeWidget(b); grid_->setObjectName("probeeditgrid"); grid_->setHeaderHidden(true); grid_->setColumnCount(2); grid_->setIndentation(12); grid_->setGeometry(chainDu(this, 7, 7, 410, 230)); grid_->setColumnWidth(0, grid_->width() / 2);
    msg_ = new QLabel(b); msg_->setWordWrap(true); msg_->setGeometry(chainDu(this, 7, 240, 410, 20));
    auto *no = button(b, "Cancel", 426, 221, 50, 16), *ok = button(b, "OK", 426, 240, 50, 16);
    connect(ok, &QPushButton::clicked, this, [this] { if (QWidget *f = grid_->focusWidget()) f->clearFocus(); run([] { probeedit_close(1); }); });
    connect(no, &QPushButton::clicked, this, [this] { run([] { probeedit_close(0); }); });
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { probeedit_close(0); }); });
    bp_widget_font(this);
}
void ProbeEditDialog::run(const std::function<void()> &fn) { fn(); bool w = probeedit_rename_warn(); QTimer::singleShot(0, this, [this, w] { if (w) QMessageBox::warning(this, str(14126), str(14125)); refresh(); emit changed(); }); }
void ProbeEditDialog::refresh() {
    if (!pdb_edit) return;
    setTitle(str(14030) + QString::fromUtf8(pdb_name(pdb_sel))); msg_->setText(QString::fromUtf8(cam_msg));
    grid_->clear(); QTreeWidgetItem *cat = nullptr;
    for (int k = 0; k < pde_rows(); k++) {
        QString n = str(pde_row_name(k));
        if (n.isEmpty()) n = QString("(string %1)").arg(pde_row_name(k));
        if (pde_row_cat(k)) { cat = new QTreeWidgetItem(grid_, { n }); cat->setFirstColumnSpanned(true); cat->setExpanded(true); continue; }
        auto *it = cat ? new QTreeWidgetItem(cat, { n }) : new QTreeWidgetItem(grid_, { n }); char v[300]; pde_row_value(k, v, sizeof v);
        if (pde_row_ro(k)) { it->setText(1, QString::fromUtf8(v)); it->setDisabled(true); continue; }
        if (pde_row_enum(k)) {
            auto *cb = new QComboBox; cb->setFrame(false); int val, sid; const char *t;
            for (int e = 0; pde_enum(k, e, &val, &sid, &t); e++) { QString s = sid ? str(sid) : QString::fromUtf8(t); cb->addItem(s, val); if (s == QString::fromUtf8(v) || QString::number(val) == v) cb->setCurrentIndex(e); }
            connect(cb, QOverload<int>::of(&QComboBox::activated), this, [this, cb, k](int i) { QByteArray x = cb->itemData(i).toByteArray(); run([k, x] { pde_set(k, x.constData()); }); });
            grid_->setItemWidget(it, 1, cb); continue;
        }
        auto *e = new QLineEdit(QString::fromUtf8(v)); e->setFrame(false);
        connect(e, &QLineEdit::editingFinished, this, [this, e, k] { if (!e->isModified()) return; e->setModified(false); QByteArray x = e->text().toUtf8(); run([k, x] { pde_set(k, x.constData()); }); });
        grid_->setItemWidget(it, 1, e);
    }
}

/* ---- Probe Configuration (103). Not drawn: the group icons 3017 / 3018 (not extracted). Apply: no handler found, as in dialog 101 */
ProbeCfgDialog::ProbeCfgDialog(QWidget *parent) : FloatDlg("Probe Configuration", parent) {
    setObjectName("probecfgdlg"); setBodySize(chainDu(this, 0, 0, 321, 301).size());
    QWidget *b = body();
    static const struct { const char *t; int y; const char *flt; } row[4] = { { "Renishaw Machine File (.RenMF)", 7, "Renishaw Machine File (*.RenMF)" }, { "NC File", 34, "" }, { "Custom Macro Path", 61, "" }, { "Probe Database File", 88, "Probe database (*.RenPD)" } };
    for (int k = 0; k < 4; k++) {
        (new QLabel(row[k].t, b))->setGeometry(chainDu(this, 40, row[k].y, 200, 10));
        path_[k] = new QLineEdit(b); path_[k]->setGeometry(chainDu(this, 40, row[k].y + 12, 252, 13));
        auto *q = button(b, "...", 297, row[k].y + 12, 17, 13); QString f = row[k].flt;
        connect(q, &QPushButton::clicked, this, [this, k, f] { QString s = k == PCFG_MACRO ? QFileDialog::getExistingDirectory(this, QString(), path_[k]->text()) : k == PCFG_NC ? QFileDialog::getSaveFileName(this, QString(), path_[k]->text()) : QFileDialog::getOpenFileName(this, QString(), path_[k]->text(), f); if (!s.isEmpty()) path_[k]->setText(s); });
    }
    static const char *dn[2] = { "Point Approach distance", "Safety plane" };
    for (int k = 0; k < 2; k++) { (new QLabel(dn[k], b))->setGeometry(chainDu(this, 17, 126 + 22 * k, 83, 8)); dist_[k] = new QLineEdit(b); dist_[k]->setGeometry(chainDu(this, 101, 123 + 22 * k, 40, 14)); }
    auto *pic = new QLabel(b); pic->setGeometry(chainDu(this, 160, 121, 145, 145)); if (Icons::hasImage("#file:mcproberes_BMP_3022.png")) { pic->setPixmap(Icons::image("#file:mcproberes_BMP_3022.png")); pic->setScaledContents(true); }
    auto *ok = bitmapButton(b, 7003, "OK", 163, 276), *no = bitmapButton(b, 7005, "Cancel", 201, 276); bitmapButton(b, 7004, "Apply", 239, 276); bitmapButton(b, 7006, "Help", 278, 276)->setEnabled(false);
    connect(ok, &QPushButton::clicked, this, [this] { close(1); }); connect(no, &QPushButton::clicked, this, [this] { close(0); }); connect(this, &FloatDlg::closeClicked, this, [this] { close(0); });
    bp_widget_font(this);
}
void ProbeCfgDialog::refresh() {
    if (!show_probecfg) return;
    for (int k = 0; k < 4; k++) path_[k]->setText(QString::fromUtf8(pcfg_path[k]));
    for (int k = 0; k < 2; k++) dist_[k]->setText(QString::number(pcfg_dist(k), 'f', pdb_prec()));
}
void ProbeCfgDialog::close(int ok) {
    double v[2]; for (int k = 0; k < 2; k++) { bool good; v[k] = dist_[k]->text().toDouble(&good); if (!good) v[k] = pcfg_dist(k); }
    if (ok) for (int k = 0; k < 4; k++) qstrncpy(pcfg_path[k], path_[k]->text().toUtf8().constData(), sizeof pcfg_path[k]);
    probecfg_close(ok, v[0], v[1]); emit changed();
}
