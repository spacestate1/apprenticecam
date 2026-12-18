/* The Machine Component Manager of the lathe Stock Setup (core_ui cui_lstock.c: the model and its citations). The frame is template 1178
   (name, tabs, OK / Cancel), the page 1266 / 1277 below the tabs, all in dialog units (chainDu). As in mdefdlg.cpp the sheet grows to its
   largest page (CTabDialog::SetWindowSizes @18016af10: its exact offsets NOT DECODED). */
#include "lcompdlg.h"
#include "bpdlg.h"
#include "icons.h"
extern "C" {
#include "core_ui/core_ui.h"
}
#include <QBitmap>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QTabBar>
#include <algorithm>

static QString plain(const char *t) { QString s = QString::fromUtf8(t ? t : ""); s.remove('&'); return s; }

LcompDialog::LcompDialog(QWidget *parent) : FloatDlg("", parent) {
    setObjectName("lcomp");
    const MdTmpl *t = md_tmpl(1178); QWidget *b = body();
    int pw = 0, ph = 0; int ntab; { const char *tt[4]; ntab = lcd_tabs(tt); } opened_ = lcd_page();
    for (int p : { lcd_page(), ntab > 1 ? 1277 : 0 }) if (const MdTmpl *q = md_tmpl(p)) { pw = std::max(pw, q->w); ph = std::max(ph, q->h); }
    QRect tr; int grow = 0;
    for (int i = 0; i < t->n; i++) if (t->ctl[i].kind == MDK_TAB) {
        const MdCtl *c = &t->ctl[i]; tr = chainDu(this, c->x, c->y, pw, ph + 14); grow = tr.width() - chainDu(this, 0, 0, c->w, 1).width();
        tabs_ = new QTabBar(b); tabs_->setGeometry(tr.x(), tr.y(), tr.width(), 24); tabs_->setDrawBase(true);
        const char *tt[4]; int n = lcd_tabs(tt); for (int k = 0; k < n; k++) tabs_->addTab(QString::fromUtf8(tt[k]));
        connect(tabs_, &QTabBar::currentChanged, this, [this](int k) { if (!filling_ && k >= 0) act([k] { lcd_set_tab(k); }); });
        page_ = new QWidget(b); page_->setGeometry(tr.x(), tr.y() + 24, tr.width(), tr.height() - 24);
    }
    const int by = tr.bottom() + chainDu(this, 0, 0, 1, 9).height(); int bh = 0;
    for (int i = 0; i < t->n; i++) {
        const MdCtl *c = &t->ctl[i]; QRect r = chainDu(this, c->x, c->y, c->w, c->h);
        if (c->kind == MDK_STATIC) { auto *l = new QLabel(plain(c->text), b); l->setGeometry(r.adjusted(0, -2, 10, 2)); }
        else if (c->id == 833) { name_ = new QLineEdit(b); name_->setGeometry(r); name_->setMaxLength(0x77);   /* CComponentDlg: LimitText(0x77) */
            connect(name_, &QLineEdit::editingFinished, this, [this] { if (!filling_) lcd_set_name(name_->text().toUtf8().constData()); }); }
        else if (c->id == 1 || c->id == 2 || c->id == 9) {
            auto *p = new QPushButton(plain(c->text), b); p->setGeometry(r.x() + std::max(0, grow), by, r.width(), r.height()); p->setAutoDefault(false); bh = r.height(); btns_ << p;
            if (c->id == 9) p->setEnabled(false);          /* Help: not ours */
            else if (c->id == 1) connect(p, &QPushButton::clicked, this, [this] { act([] { lcd_ok(); }); });
            else connect(p, &QPushButton::clicked, this, [this] { act([] { lcd_cancel(); }); });
        }
    }
    setBodySize(QSize(tr.right() + chainDu(this, 0, 0, 7, 1).width(), by + bh + chainDu(this, 0, 0, 1, 7).height()));
    connect(this, &FloatDlg::closeClicked, this, [this] { act([] { lcd_cancel(); }); });
    bp_widget_font(this);
}
void LcompDialog::act(const std::function<void()> &fn) {
    if (withGL) withGL(fn); else fn();
    if (lcd_open) refresh();
    emit changed();
}
void LcompDialog::build(int page) {
    for (const Ctl &c : ctls_) delete c.w;
    ctls_.clear(); built_ = page;
    const MdTmpl *t = md_tmpl(page); if (!t) return;
    for (int i = 0; i < t->n; i++) {
        const MdCtl *c = &t->ctl[i]; const unsigned id = c->id; QRect r = chainDu(this, c->x, c->y, c->w, c->h); QWidget *w = nullptr;
        if (id == 4294901759u && (c->flags & 1)) continue;    /* a hidden static */
        switch (c->kind) {
        case MDK_RADIO: { auto *k = new QRadioButton(plain(c->text), page_); k->setGeometry(r.adjusted(0, -2, 14, 2)); k->setAutoExclusive(false);
            connect(k, &QRadioButton::clicked, this, [this, id] { if (!filling_) act([id] { lcd_click(id); }); }); w = k; } break;
        case MDK_LISTVIEW: { auto *l = new QListWidget(page_); l->setGeometry(r); l->setViewMode(QListView::IconMode); l->setMovement(QListView::Static); l->setIconSize(QSize(53, 80)); l->setFlow(QListView::LeftToRight); l->setWrapping(false);
            connect(l, &QListWidget::currentRowChanged, this, [this, id](int k) { if (!filling_ && k >= 0) act([id, k] { lcd_select(id, k); }); }); w = l; } break;   /* 1199's 225: the image list 0x35 x 0x50 (FUN_18004a920) */
        case MDK_PICTURE: case MDK_STATIC: { auto *l = new QLabel(plain(c->text), page_); l->setGeometry(c->w > 100 ? r : r.adjusted(0, -2, 10, 2)); w = l; } break;
        case MDK_ETCH: { auto *f = new QFrame(page_); f->setFrameShape(QFrame::HLine); f->setFrameShadow(QFrame::Sunken); f->setGeometry(r.x(), r.y(), r.width(), 2); w = f; } break;
        case MDK_GROUP: { auto *g = new QGroupBox(plain(c->text), page_); g->setGeometry(r); g->lower(); w = g; } break;
        case MDK_EDIT: { auto *e = new QLineEdit(page_); e->setGeometry(r);
            connect(e, &QLineEdit::editingFinished, this, [this, e, id] { if (filling_ || !e->isModified()) return; e->setModified(false); QByteArray t = e->text().toUtf8(); act([id, t] { lcd_edit(id, t.constData()); }); }); w = e; } break;
        case MDK_CHECK: { auto *k = new QCheckBox(plain(c->text), page_); k->setGeometry(r.adjusted(0, -2, 14, 2));
            connect(k, &QCheckBox::clicked, this, [this, id] { if (!filling_) act([id] { lcd_click(id); }); }); w = k; } break;
        case MDK_COMBO: { auto *m = new QComboBox(page_); m->setGeometry(r.x(), r.y(), r.width(), chainDu(this, 0, 0, 0, 14).height());
            connect(m, QOverload<int>::of(&QComboBox::activated), this, [this, id](int k) { if (!filling_) act([id, k] { lcd_select(id, k); }); }); w = m; } break;
        case MDK_TRACKBAR: { auto *s = new QSlider(Qt::Horizontal, page_); s->setGeometry(r); w = s; } break;
        case MDK_BUTTON: case MDK_BMPBTN: { QString s = plain(c->text); if (c->flags & 4) s.replace(" On ", "\nOn "); auto *p = new QPushButton(s, page_); p->setGeometry(r); p->setAutoDefault(false);
            connect(p, &QPushButton::clicked, this, [this, id] { act([id] { lcd_click(id); }); }); w = p; } break;
        default: break;
        }
        if (!w) continue;
        w->setFont(name_->font()); ctls_.append({ id, c->kind, w });
    }
}
void LcompDialog::refresh() {
    if (!lcd_open) return;
    filling_ = true;
    setTitle(QString::fromUtf8(lcd_title()));
    if (!name_->hasFocus()) name_->setText(QString::fromUtf8(lcd_name()));
    tabs_->setCurrentIndex(lcd_tab);
    if (built_ != lcd_page()) build(lcd_page());
    for (const Ctl &c : ctls_) {
        if (c.id == 4294901759u) { c.w->show(); continue; }
        c.w->setVisible(lcd_shown(c.id)); c.w->setEnabled(c.kind == MDK_STATIC || c.kind == MDK_GROUP ? lcd_shown(c.id) : lcd_enabled(c.id));
        if (auto *l = qobject_cast<QLabel *>(c.w)) if (int b = lcd_bitmap(c.id, 0)) { QPixmap px = Icons::image(QString("#file:mcmachinedefres_BMP_%1.png").arg(b));
            /* UIBitmap::SetTransparencyColor: 0xc0c0c0 (FUN_18004aed0, FUN_1800d3c20), the center's 0x53a 0xff00 (FUN_1800ed100) */
            if (!px.isNull()) px.setMask(QBitmap::fromImage(px.toImage().createMaskFromColor(b == 0x53a ? qRgb(0, 255, 0) : qRgb(192, 192, 192), Qt::MaskInColor)));
            l->setPixmap(px); l->resize(px.isNull() ? l->size() : px.size()); continue; }
        if (auto *lw = qobject_cast<QListWidget *>(c.w)) {
            const char *it[16]; int sel = -1, n = lcd_combo(c.id, it, &sel);
            if (lw->count() != n) { lw->clear(); for (int i = 0; i < n; i++) lw->addItem(new QListWidgetItem(QIcon(Icons::image(QString("#file:mcmachinedefres_BMP_%1.png").arg(lcd_bitmap(c.id, i)))), QString::fromUtf8(it[i]))); }
            lw->setCurrentRow(sel); continue;
        }
        if (auto *rb = qobject_cast<QRadioButton *>(c.w)) { rb->setChecked(lcd_checked(c.id)); continue; }
        const char *lab = lcd_label(c.id);
        if (auto *l = qobject_cast<QLabel *>(c.w)) { if (lab) l->setText(QString::fromUtf8(lab)); }
        else if (auto *g = qobject_cast<QGroupBox *>(c.w)) { if (lab) g->setTitle(QString::fromUtf8(lab)); }
        else if (auto *e = qobject_cast<QLineEdit *>(c.w)) { if (!e->isModified() || !e->hasFocus()) { e->setText(QString::fromUtf8(lcd_text(c.id))); e->setCursorPosition(0); } }
        else if (auto *k = qobject_cast<QCheckBox *>(c.w)) k->setChecked(lcd_checked(c.id));
        else if (auto *m = qobject_cast<QComboBox *>(c.w)) { const char *it[16]; int sel = -1, n = lcd_combo(c.id, it, &sel); if (m->count() != n) { m->clear(); for (int i = 0; i < n; i++) m->addItem(QString::fromUtf8(it[i])); } m->setCurrentIndex(sel); }
    }
    filling_ = false;
}
bool LcompDialog::testSet(const QString &key, const QString &v) {
    if (key == "ok") { btns_.value(0)->click(); return true; }
    if (key == "cancel") { btns_.value(1)->click(); return true; }
    if (key == "tab") { tabs_->setCurrentIndex(v.toInt()); return true; }
    const unsigned id = key.toUInt();
    for (const Ctl &c : ctls_) if (c.id == id && c.w->isVisible() && c.w->isEnabled()) {
        if (auto *e = qobject_cast<QLineEdit *>(c.w)) { e->setText(v); e->setModified(true); emit e->editingFinished(); return true; }
        if (auto *m = qobject_cast<QComboBox *>(c.w)) { m->setCurrentIndex(v.toInt()); emit m->activated(v.toInt()); return true; }
        if (auto *b = qobject_cast<QAbstractButton *>(c.w)) { b->click(); return true; }
        if (auto *l = qobject_cast<QListWidget *>(c.w)) { l->setCurrentRow(v.toInt()); return true; }
    }
    return false;
}
bool LcompDialog::fits() const { const char *tt[4]; return opened_ == (lcd_tabs(tt) > 1 ? 1266 : lcd_page()); }
