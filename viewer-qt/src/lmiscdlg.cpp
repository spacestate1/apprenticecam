#include "lmiscdlg.h"
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QRadioButton>
#include <QGroupBox>
#include <QComboBox>
#include <QTabBar>
#include <cstdio>
#include <cstring>

/* the sheet: the tab strip (the page's tab text = its template title), the page (dialog units of its template), OK / Cancel (the property sheet's;
   Help NOT DECODED). Radios: the controls cui_lmisc.c binds as radios (spindle 1539 / 1540, level options 1530..1532, Push / Pull 1631 / 1632,
   Clamp / Un-clamp / Re-position 1571 / 1572 / 1574, Advance / Retract 1573 / 1326) - each its own (the binding decides what is checked) */
static bool is_radio(unsigned id) {
    return id == 1539 || id == 1540 || (id >= 1530 && id <= 1532) || id == 1631 || id == 1632 || id == 1571 || id == 1572 || id == 1574 || id == 1573 || id == 1326 ||
        id == 5400 || id == 5401 || id == 1933 || id == 1935 || id == 5262 || id == 5263;   /* the Mill-Turn pages (5342 / 5343): Left / Right, Rapid / Feed, CW / CCW */
}
LmiscDialog::LmiscDialog(QWidget *parent, bool cust) : FloatDlg(cust ? "Custom Parameters" : "Lathe misc operation", parent), cust_(cust) {
    setObjectName(cust ? "lmisccust" : "lmisc");
    setClosable(true);
    connect(this, &FloatDlg::closeClicked, this, [this] { if (cust_) run([] { lmc_set(2, nullptr); }); else run([] { lmisc_cancel(); }); });
}
void LmiscDialog::build(int opcode) {
    delete page_; page_ = nullptr; ctls_.clear();
    int tpl = cust_ ? 2540 : lmisc_template(opcode); built_ = opcode;
    const LmTpl *title = nullptr;
    for (const LmTpl *c = LM_TPL; c->text; c++) if ((int)c->tpl == tpl && c->kind == 'T') title = c;
    if (!title) return;
    setTitle(QString::fromUtf8(cust_ ? title->text : lmisc_name(opcode)));
    QRect pg = chainDu(this, 0, 0, title->w, title->h);
    int tabH = cust_ ? 0 : 26, btnH = chainDu(this, 0, 0, 36, 18).height(), bw = chainDu(this, 0, 0, 50, 0).width();
    page_ = new QWidget(body()); page_->setGeometry(0, 0, pg.width() + 8, tabH + pg.height() + btnH + 16);
    if (!cust_) { auto *tabs = new QTabBar(page_); tabs->addTab(QString::fromUtf8(title->text)); tabs->setGeometry(4, 0, pg.width(), tabH); }
    QWidget *p = new QWidget(page_); p->setGeometry(4, tabH, pg.width(), pg.height());
    for (const LmTpl *c = LM_TPL; c->text; c++) {
        if ((int)c->tpl != tpl || c->kind == 'T') continue;
        QRect r = chainDu(this, c->x, c->y, c->w, c->h); QString t = QString::fromUtf8(c->text); QWidget *w = nullptr;
        if (c->kind == 'G') { auto *g = new QGroupBox(t, p); g->setGeometry(r); g->lower(); w = g; }
        else if (c->kind == 'K') {
            auto *g = new QGroupBox(t, p); g->setGeometry(r); g->setCheckable(true); g->lower(); w = g;
            connect(g, &QGroupBox::clicked, this, [this, c] { if (filling_) return; run([c] { lmisc_set(c->id, nullptr); }); });
        }
        else if (c->kind == 'L') {
            auto *b = new QComboBox(p); b->setGeometry(QRect(r.x(), r.y(), r.width(), chainDu(this, 0, 0, 0, 14).height())); w = b;   /* the template's height is the open list's */
            connect(b, &QComboBox::activated, this, [this, c](int i) { if (filling_) return; QByteArray v = QByteArray::number(i); run([c, v] { lmisc_set(c->id, v.constData()); }); });
        }
        else if (c->kind == 'S') { auto *l = new QLabel(t, p); l->setGeometry(r); w = l; }
        else if (c->kind == 'E') {
            auto *e = new QLineEdit(p); e->setGeometry(r);
            connect(e, &QLineEdit::editingFinished, this, [this, c, e] { if (filling_) return; QByteArray v = e->text().toUtf8();
                bool cu = cust_; run([c, v, cu] { if (cu) lmc_set(c->id, v.constData()); else lmisc_set(c->id, v.constData()); }); });
            w = e;
        } else if (c->kind == 'B') {
            auto *b = new QPushButton(t, p); b->setGeometry(r);
            connect(b, &QPushButton::clicked, this, [this, c] { bool cu = cust_; run([c, cu] { if (cu) lmc_set(c->id, nullptr); else lmisc_set(c->id, nullptr); }); });
            w = b;
        } else if (is_radio(c->id)) {
            auto *x = new QRadioButton(t, p); x->setGeometry(r); x->setAutoExclusive(false);
            connect(x, &QRadioButton::clicked, this, [this, c] { if (filling_) return; run([c] { lmisc_set(c->id, nullptr); }); });
            w = x;
        } else {
            auto *x = new QCheckBox(t, p); x->setGeometry(r);
            connect(x, &QCheckBox::clicked, this, [this, c] { if (filling_) return; run([c] { lmisc_set(c->id, nullptr); }); });
            w = x;
        }
        ctls_.push_back({ c, w });
    }
    if (cust_) { setBodySize(QSize(pg.width() + 8, pg.height() + 8)); page_->setGeometry(0, 0, pg.width() + 8, pg.height() + 8); page_->show(); return; }   /* OK / Cancel / Help: the template's */
    int y = tabH + pg.height() + 8;
    auto *ok = new QPushButton("OK", page_), *cancel = new QPushButton("Cancel", page_);
    ok->setGeometry(pg.width() + 4 - 2 * bw - 6, y, bw, btnH); cancel->setGeometry(pg.width() + 4 - bw, y, bw, btnH);
    connect(ok, &QPushButton::clicked, this, [this] { run([] { lmisc_ok(); }); });
    connect(cancel, &QPushButton::clicked, this, [this] { run([] { lmisc_cancel(); }); });
    setBodySize(QSize(pg.width() + 8, y + btnH + 8));
    page_->show();
}
void LmiscDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void LmiscDialog::refresh() {
    if (!show_lmisc || (cust_ && !lmc_open)) return;
    if (built_ != lmisc_opcode || !page_) build(lmisc_opcode);
    filling_ = true;
    for (Ctl &k : ctls_) {
        const LmTpl *c = k.c;
        if (c->kind == 'S' && !cust_) { if (const char *l = lmisc_label(c)) static_cast<QLabel *>(k.w)->setText(QString::fromUtf8(l)); }
        if (c->kind == 'G' || c->kind == 'S') continue;
        k.w->setEnabled(lmisc_ctl_enabled(c) != 0);
        if (cust_) { k.w->setEnabled(c->id != 9); if (auto *e = qobject_cast<QLineEdit *>(k.w)) { char t[64]; lmc_text(c, t, sizeof t); if (!e->hasFocus()) e->setText(QString::fromUtf8(t)); } continue; }
        if (auto *e = qobject_cast<QLineEdit *>(k.w)) { char t[64]; lmisc_ctl_text(c, t, sizeof t); if (!e->hasFocus()) e->setText(QString::fromUtf8(t)); }
        else if (auto *b = qobject_cast<QComboBox *>(k.w)) {
            b->clear(); for (int i = 0; i < lmisc_combo_n(c); i++) { char t[0x60]; lmisc_combo_item(c, i, t, sizeof t); b->addItem(QString::fromUtf8(t)); }
            b->setCurrentIndex(lmisc_combo_sel(c));
        }
        else if (auto *g = qobject_cast<QGroupBox *>(k.w)) g->setChecked(lmisc_ctl_checked(c) != 0);
        else if (auto *x = qobject_cast<QRadioButton *>(k.w)) x->setChecked(lmisc_ctl_checked(c) != 0);
        else if (auto *x = qobject_cast<QCheckBox *>(k.w)) x->setChecked(lmisc_ctl_checked(c) != 0);
    }
    filling_ = false;
}
