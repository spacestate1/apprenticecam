#include "xformopdlg.h"
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QRadioButton>
#include <QGroupBox>
#include <QListWidget>
#include <QTabBar>
#include <QSignalBlocker>

#include <QMenu>
#include <QFileDialog>
#include "icons.h"
#include "textfit.h"
extern const OpSheet XFOP_SHEET = { "Transform Operation Parameters", "xformop", "Type and Methods", XF_TPL, &show_xfop, &xfop_page, xfop_tpl, 606, xfop_type_name,
    xfop_ctl_enabled, xfop_ctl_checked, xfop_ctl_text, xfop_label, xfop_set, xfop_ok, xfop_cancel,
    "apprenticeCAM: the greyed choices (Geometry, Create new operations, Subprogram, Assign new, Mirror by line, To plane) are NOT DECODED / "
    "NOT PORTED. Unchecked against Mastercam except Rotate about a plane.", nullptr, xfop_bitmap };
static const char *smTab1(void) { return "Source operations"; }
extern const OpSheet SMOP_SHEET = { "Stock model", "stockmodelop", "Stock definition", SM_TPL, &show_smop, &smop_page, smop_tpl, 25600, smTab1,
    smop_ctl_enabled, smop_ctl_checked, smop_ctl_text, smop_label, smop_set, smop_ok, smop_cancel,
    "apprenticeCAM: the stock is cut by our own Verify engine (View Stock Model), not Mastercam's; no operation uses it. The greyed choices are NOT DECODED / NOT PORTED.",
    smop_ctl_shown, smop_bitmap };

XformOpDialog::XformOpDialog(const OpSheet &sh, QWidget *parent) : FloatDlg(sh.title, parent), s_(sh) {
    setObjectName(sh.name); setClosable(true);
    connect(this, &FloatDlg::closeClicked, this, [this] { run([this] { s_.cancel(); }); });
}
void XformOpDialog::build(int tpl) {
    if (page_) { page_->hide(); page_->deleteLater(); }
    ctls_.clear(); list_ = nullptr; built_ = tpl;
    const LmTpl *title = nullptr;
    for (const LmTpl *c = s_.tpl; c->text; c++) if ((int)c->tpl == tpl && c->kind == 'T') title = c;
    if (!title) return;
    QRect pg = chainDu(this, 0, 0, title->w, title->h);
    int tabH = 26, btnH = chainDu(this, 0, 0, 36, 18).height(), bw = chainDu(this, 0, 0, 50, 0).width(), noteH = 34;
    page_ = new QWidget(body()); page_->setGeometry(0, 0, pg.width() + 8, tabH + pg.height() + noteH + btnH + 16);
    tabs_ = new QTabBar(page_); tabs_->setGeometry(4, 0, pg.width(), tabH);
    tabs_->addTab(s_.tab0); tabs_->addTab(QString::fromUtf8(s_.tab1()));
    tabs_->setCurrentIndex(*s_.page);
    connect(tabs_, &QTabBar::currentChanged, this, [this](int i) { if (!filling_) run([this, i] { *s_.page = i; }); });
    QWidget *p = new QWidget(page_); p->setGeometry(4, tabH, pg.width(), pg.height());
    for (const LmTpl *c = s_.tpl; c->text; c++) {
        if ((int)c->tpl != tpl || c->kind == 'T') continue;
        QRect r = chainDu(this, c->x, c->y, c->w, c->h); QString t = QString::fromUtf8(c->text); QWidget *w = nullptr;
        if (c->kind == 'G') { auto *g = new QGroupBox(t, p); g->setGeometry(r); g->lower(); w = g;
            if (c->id == 1441) { g->setCheckable(true); connect(g, &QGroupBox::clicked, this, [this, c] { if (!filling_) run([this, c] { s_.set(c->id, nullptr); }); }); } }
        /* a template static / radio / check as the op dialog places them (opdlg.cpp PFK_STATIC r.adjusted(0, -1, 0, 3), PFK_RADIO / PFK_CHECK
           r.adjusted(0, -2, 0, 4)): the dialog font's line box is taller than the 8 / 10 dialog units the template gives (textfit 2026-12-11) */
        else if (c->kind == 'S') { auto *l = new QLabel(t, p); l->setGeometry(r.adjusted(0, -1, 0, 3)); w = l; }
        else if (c->kind == 'L') {
            list_ = new QListWidget(p); list_->setGeometry(r); w = list_;
            connect(list_, &QListWidget::itemChanged, this, [this](QListWidgetItem *it) { if (filling_) return; int i = list_->row(it), on = it->checkState() == Qt::Checked; run([i, on] { xfop_src_set(i, on); }); });
        } else if (c->kind == 'E') {
            auto *e = new QLineEdit(p); e->setGeometry(r);
            connect(e, &QLineEdit::editingFinished, this, [this, c, e] { if (filling_) return; QByteArray v = e->text().toUtf8(); run([this, c, v] { s_.set(c->id, v.constData()); }); });
            w = e;
        } else if (c->kind == 'B') { auto *b = new QPushButton(t, p); b->setGeometry(r); connect(b, &QPushButton::clicked, this, [this, c] { push(c->id); }); w = b;
            if (s_.bitmap) if (const char *bm = s_.bitmap(c)) {   /* Mastercam's bitmap buttons (UI-5): the picture, the template's caption as tooltip (ours) */
                QPixmap pm = Icons::image(QString("#file:%1.png").arg(bm));
                if (!pm.isNull()) { b->setText(QString()); b->setIcon(QIcon(pm)); b->setIconSize(pm.size()); if (!t.isEmpty()) b->setToolTip(t); } } }
        else if (c->kind == 'R') {
            /* a radio 12 dialog units wide or less (614's Mirror about ... 1946-1948 / 3269 / 3270, 10 du) has no room for text after its 13 px
               circle in Mastercam either (Windows clips a button's text to its rectangle): the circle alone, the template text as tooltip (ours) */
            bool bare = c->w <= 12 && !t.isEmpty();
            auto *x = new QRadioButton(bare ? QString() : t, p); x->setGeometry(r.adjusted(0, -2, 0, 4)); if (bare) x->setToolTip(t);
            if (c->h >= 16) x->setProperty("textfit_multiline", true); if (c->id == 1936) x->setToolTip("About the origin"); if (c->id == 1937) x->setToolTip("About a point"); x->setAutoExclusive(false);
            connect(x, &QRadioButton::clicked, this, [this, c] { if (!filling_) run([this, c] { s_.set(c->id, nullptr); }); });
            w = x;
        } else {
            auto *x = new QCheckBox(t, p); x->setGeometry(r.adjusted(0, -2, 0, 4));
            if (c->h >= 16) x->setProperty("textfit_multiline", true);   /* two lines' height: wraps from the top (BS_MULTILINE, textfit.cpp FitStyle) */
            connect(x, &QCheckBox::clicked, this, [this, c] { if (!filling_) run([this, c] { s_.set(c->id, nullptr); }); });
            w = x;
        }
        ctls_.push_back({ c, w });
    }
    int y = tabH + pg.height() + 4;
    auto *note = new QLabel(s_.note, page_);
    note->setWordWrap(true); note->setGeometry(8, y, pg.width() - 2 * bw - 24, noteH + btnH);
    auto *ok = new QPushButton("OK", page_), *cancel = new QPushButton("Cancel", page_);
    ok->setGeometry(pg.width() + 4 - 2 * bw - 6, y + noteH, bw, btnH); cancel->setGeometry(pg.width() + 4 - bw, y + noteH, bw, btnH);
    connect(ok, &QPushButton::clicked, this, [this] { run([this] { s_.ok(); }); });
    connect(cancel, &QPushButton::clicked, this, [this] { run([this] { s_.cancel(); }); });
    setBodySize(QSize(pg.width() + 8, y + noteH + btnH + 8));
    /* the templates' font (user decision UI-4, TextFit::dialogFont, as chaindlg.cpp dlg_font / opdlg.cpp dlgFont): the page and every control
       (the ribbon theme's style sheet stops the inheritance) */
    { QFont f = TextFit::dialogFont(page_->font()); page_->setFont(f); for (QWidget *c : page_->findChildren<QWidget *>()) c->setFont(f); }
    page_->show();
}
/* Stock Model's pickers (Select... plane, Solid..., File...): ours - menus / the file dialog */
void XformOpDialog::push(unsigned id) {
    QByteArray v;
    if (id == 960 || id == 3330 || id == 1566) {
        QMenu m; if (id != 3330) { int ids[256], n = planes_row_ids(ids, 256); for (int i = 0; i < n; i++) m.addAction(QString::fromUtf8(plane_name(ids[i])))->setData(ids[i]); }
        else for (int i = 0; i < F.nsolids; i++) m.addAction(QString("Solid %1").arg(i + 1))->setData(i + 1);
        QAction *a = m.exec(QCursor::pos()); if (!a) return; v = QByteArray::number(a->data().toInt());
    } else if (id == 1253) {
        QString f = QFileDialog::getOpenFileName(this, "Stock file", QString(), "STL (*.stl *.STL)"); if (f.isEmpty()) return; v = f.toUtf8();
    } else { run([this, id] { s_.set(id, nullptr); }); return; }
    run([this, id, v] { s_.set(id, v.constData()); });
}
void XformOpDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void XformOpDialog::refresh() {
    if (!*s_.show) return;
    if (built_ != s_.cur() || !page_) build(s_.cur());
    filling_ = true;
    tabs_->setCurrentIndex(*s_.page);
    tabs_->setTabText(1, QString::fromUtf8(s_.tab1()));
    for (Ctl &k : ctls_) {
        const LmTpl *c = k.c;
        if (c->kind == 'S' && s_.shown) k.w->setVisible(s_.shown(c) != 0);
        if (c->kind == 'S') { if (auto *l = qobject_cast<QLabel *>(k.w)) l->setText(QString::fromUtf8(s_.label(c))); continue; }
        if (c->kind == 'L') {
            while (list_->count() > xfop_src_n()) delete list_->takeItem(list_->count() - 1);
            while (list_->count() < xfop_src_n()) list_->addItem("");
            for (int i = 0; i < xfop_src_n(); i++) { int on, ok; QString t = QString::fromUtf8(xfop_src_text(i, &on, &ok)); QListWidgetItem *it = list_->item(i);
                it->setText(t); it->setFlags(ok ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable : Qt::NoItemFlags); it->setCheckState(on ? Qt::Checked : Qt::Unchecked); }
            continue;
        }
        if (s_.shown) k.w->setVisible(s_.shown(c) != 0);
        k.w->setEnabled(s_.enabled(c) != 0);
        if (auto *e = qobject_cast<QLineEdit *>(k.w)) { char t[600]; s_.text(c, t, sizeof t); if (!e->hasFocus()) e->setText(QString::fromUtf8(t)); }
        else if (auto *g = qobject_cast<QGroupBox *>(k.w)) { if (g->isCheckable()) g->setChecked(s_.checked(c) != 0); }
        else if (auto *x = qobject_cast<QRadioButton *>(k.w)) x->setChecked(s_.checked(c) != 0);
        else if (auto *x = qobject_cast<QCheckBox *>(k.w)) x->setChecked(s_.checked(c) != 0);
    }
    filling_ = false;
}
