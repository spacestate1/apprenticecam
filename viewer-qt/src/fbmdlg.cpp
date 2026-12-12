#include "fbmdlg.h"
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QRadioButton>
#include <QGroupBox>
#include <QComboBox>
#include <QListWidget>

/* the sheet: the page list (left), the page (its template's dialog units), the note, Detect (the sheet's toolbar button 2218, FUN_1800ca250) / OK /
   Cancel. Checks / radios / group checks / combos / edits call fbmdlg_set; what they show comes back from core_ui on refresh() */
FbmDialog::FbmDialog(QWidget *parent) : FloatDlg("FBM Drill", parent) {
    setObjectName("fbmdrill"); setClosable(true);
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { fbmdlg_cancel(); }); });
    int lw = 170, tplW = 0, tplH = 0;
    for (const LmTpl *c = FB_TPL; c->text; c++) if (c->kind == 'T') { QRect r = chainDu(this, 0, 0, c->w, c->h); tplW = std::max(tplW, r.width()); tplH = std::max(tplH, r.height()); }
    int btnH = chainDu(this, 0, 0, 36, 18).height(), bw = chainDu(this, 0, 0, 50, 0).width(), noteH = 34;
    frame_ = new QWidget(body()); frame_->setGeometry(0, 0, lw + tplW + 12, tplH + noteH + btnH + 16);
    pages_ = new QListWidget(frame_); pages_->setGeometry(4, 4, lw, tplH - 4);
    connect(pages_, &QListWidget::currentRowChanged, this, [this](int i) { if (!filling_ && i >= 0) run([i] { fbmdlg_set_page(i); }); });
    int y = tplH + 4;
    note_ = new QLabel(frame_); note_->setWordWrap(true); note_->setGeometry(8, y, lw + tplW - 3 * bw - 24, noteH + btnH);
    auto *det = new QPushButton("Detect", frame_), *ok = new QPushButton("OK", frame_), *cancel = new QPushButton("Cancel", frame_);
    int x0 = lw + tplW + 8;
    det->setGeometry(x0 - 3 * bw - 12, y + noteH, bw, btnH); ok->setGeometry(x0 - 2 * bw - 6, y + noteH, bw, btnH); cancel->setGeometry(x0 - bw, y + noteH, bw, btnH);
    det->setToolTip("Detect (button 2218, FUN_1800ca250)");
    connect(det, &QPushButton::clicked, this, [this] { run([] { fbmdlg_detect(); }); });
    connect(ok, &QPushButton::clicked, this, [this] { run([] { fbmdlg_ok(); }); });
    connect(cancel, &QPushButton::clicked, this, [this] { run([] { fbmdlg_cancel(); }); });
    setBodySize(QSize(lw + tplW + 12, y + noteH + btnH + 8));
    frame_->show();
}
void FbmDialog::build(int tpl) {
    if (page_) { page_->hide(); page_->deleteLater(); page_ = nullptr; }
    ctls_.clear(); list_ = nullptr; built_ = tpl;
    page_ = new QWidget(frame_); page_->setGeometry(178, 0, frame_->width() - 178, frame_->height());
    if (tpl < 0) {   /* a mccore page (Coolant / Axis Combination / Misc Values): its template is not in mcmillres */
        auto *l = new QLabel("This page (mccore) is NOT PORTED for FBM Drill.", page_); l->setGeometry(10, 10, 400, 30); page_->show(); return;
    }
    for (const LmTpl *c = FB_TPL; c->text; c++) {
        if ((int)c->tpl != tpl || c->kind == 'T') continue;
        QRect r = chainDu(this, c->x, c->y, c->w, c->h); QString t = QString::fromUtf8(c->text); QWidget *w = nullptr;
        if (c->kind == 'G') {
            auto *g = new QGroupBox(t, page_); g->setGeometry(r); g->lower(); w = g;
            if (fbmdlg_ctl_checkable(c)) { g->setCheckable(true); connect(g, &QGroupBox::clicked, this, [this, c] { if (!filling_) run([c] { fbmdlg_set(c->id, nullptr); }); }); }
        } else if (c->kind == 'S') { auto *l = new QLabel(t, page_); l->setGeometry(r); l->setWordWrap(true); w = l; }
        else if (c->kind == 'L') { auto *lw = new QListWidget(page_); lw->setGeometry(r); if (tpl == 2799) list_ = lw; w = lw; }
        else if (c->kind == 'K') {
            auto *k = new QComboBox(page_); k->setGeometry(r.x(), r.y(), r.width(), chainDu(this, 0, 0, 0, 13).height());
            connect(k, QOverload<int>::of(&QComboBox::activated), this, [this, c](int i) { if (filling_) return; QByteArray v = QByteArray::number(i); run([c, v] { fbmdlg_set(c->id, v.constData()); }); });
            w = k;
        } else if (c->kind == 'E') {
            auto *e = new QLineEdit(page_); e->setGeometry(r);
            connect(e, &QLineEdit::editingFinished, this, [this, c, e] { if (filling_) return; QByteArray v = e->text().toUtf8(); run([c, v] { fbmdlg_set(c->id, v.constData()); }); });
            w = e;
        } else if (c->kind == 'B') {
            auto *b = new QPushButton(t, page_); b->setGeometry(r);
            connect(b, &QPushButton::clicked, this, [this, c] { run([c] { fbmdlg_set(c->id, nullptr); }); });
            w = b;
        } else if (fbmdlg_ctl_radio(c)) {
            auto *x = new QRadioButton(t, page_); x->setGeometry(r); x->setAutoExclusive(false);
            connect(x, &QRadioButton::clicked, this, [this, c] { if (!filling_) run([c] { fbmdlg_set(c->id, nullptr); }); });
            w = x;
        } else {
            auto *x = new QCheckBox(t, page_); x->setGeometry(r);
            connect(x, &QCheckBox::clicked, this, [this, c] { if (!filling_) run([c] { fbmdlg_set(c->id, nullptr); }); });
            w = x;
        }
        ctls_.push_back({ c, w });
    }
    page_->show();
}
void FbmDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void FbmDialog::refresh() {
    if (!show_fbmdlg) return;
    filling_ = true;
    if (pages_->count() != fbmdlg_npages()) { pages_->clear(); for (int i = 0; i < fbmdlg_npages(); i++) pages_->addItem(QString::fromUtf8(fbmdlg_page_name(i))); }
    for (int i = 0; i < pages_->count(); i++) { QListWidgetItem *it = pages_->item(i); it->setText(QString::fromUtf8(fbmdlg_page_name(i)));
        it->setFlags(fbmdlg_page_enabled(i) ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags); }
    pages_->setCurrentRow(fbmdlg_page);
    if (built_ != fbmdlg_cur_tpl() || !page_) build(fbmdlg_cur_tpl());
    note_->setText(QString::fromUtf8(fbmdlg_note()));
    for (Ctl &k : ctls_) {
        const LmTpl *c = k.c;
        k.w->setVisible(fbmdlg_ctl_visible(c) != 0);
        if (c->kind == 'S') { if (auto *l = qobject_cast<QLabel *>(k.w)) l->setText(QString::fromUtf8(fbmdlg_label(c))); k.w->setEnabled(fbmdlg_ctl_enabled(c) != 0); continue; }
        if (c->kind == 'L') {
            if (k.w == list_) { list_->clear(); for (int i = 0; i < fbmdlg_list_n(); i++) list_->addItem(QString::fromUtf8(fbmdlg_list_item(i))); }
            k.w->setEnabled(fbmdlg_ctl_enabled(c) != 0); continue;
        }
        if (c->kind == 'G') { auto *g = qobject_cast<QGroupBox *>(k.w); if (g && g->isCheckable()) { g->setChecked(fbmdlg_ctl_checked(c) != 0); g->setEnabled(fbmdlg_ctl_enabled(c) != 0); } continue; }
        k.w->setEnabled(fbmdlg_ctl_enabled(c) != 0);
        if (auto *e = qobject_cast<QLineEdit *>(k.w)) { char t[600]; fbmdlg_ctl_text(c, t, sizeof t); if (!e->hasFocus()) e->setText(QString::fromUtf8(t)); }
        else if (auto *cb = qobject_cast<QComboBox *>(k.w)) {
            int n = fbmdlg_combo_n(c); cb->clear(); char t[200];
            for (int i = 0; i < n; i++) { fbmdlg_combo_item(c, i, t, sizeof t); cb->addItem(QString::fromUtf8(t)); }
            cb->setCurrentIndex(fbmdlg_combo_sel(c));
        }
        else if (auto *x = qobject_cast<QRadioButton *>(k.w)) x->setChecked(fbmdlg_ctl_checked(c) != 0);
        else if (auto *x = qobject_cast<QCheckBox *>(k.w)) x->setChecked(fbmdlg_ctl_checked(c) != 0);
    }
    filling_ = false;
}
