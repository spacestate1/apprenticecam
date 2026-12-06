#include "hstchoptdlg.h"
#include "bpdlg.h"
#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include "core_ui/core_ui.h"
#include "core_ui/cui_opfields.h"

extern bool g_qt_scripting;

/* the template 25671 is 161 x 380 dialog units "Chain Options" (exports/mcmillres_dialogs.tsv) */
HstChainOptDlg::HstChainOptDlg(QWidget *parent) : FloatDlg("Chain Options", parent) {
    setObjectName("hstChainOpt");
    setBodySize(chainDu(this, 0, 0, 161, 380).size());
    connect(this, &FloatDlg::closeClicked, this, [this] { act(2, 1); });   /* the close box: IDCANCEL (FUN_1802d06f0) */
    bp_widget_font(this);
    hide();
}
/* a control: core_ui pf_set (the panel's buttons / radios, 3355, OK 1, Cancel 2) after the current event */
void HstChainOptDlg::act(int id, double v) {
    QTimer::singleShot(0, this, [this, id, v] {
        if (withGL) withGL([id, v] { pf_set(id, v); }); else pf_set(id, v);
        emit changed();
    });
}
void HstChainOptDlg::refresh() {
    if (box_) box_->deleteLater();
    box_ = new QWidget(body()); box_->setGeometry(0, 0, body()->width(), body()->height());
    PfShown c[96]; int n = pf_ctls(c, 96);
    for (int i = 0; i < n; i++) {
        const PfShown k = c[i]; QRect r = chainDu(this, k.x, k.y, k.w, k.h); int id = k.id;
        QString tip = QString::fromUtf8(k.tip);
        QWidget *w = nullptr;
        switch (k.kind) {
        case PFK_STATIC: { auto *l = new QLabel(QString::fromUtf8(k.text), box_); l->setGeometry(r.adjusted(0, -1, 0, 3)); w = l; } break;
        case PFK_GROUP: { auto *g = new QGroupBox(QString::fromUtf8(k.text), box_); g->setGeometry(r); g->lower();
            if (g->minimumSizeHint().width() > g->width()) g->resize(g->minimumSizeHint().width(), g->height());   /* ours: the title whole */
            w = g; } break;
        case PFK_CHECK: { auto *cb = new QCheckBox(QString::fromUtf8(k.text), box_); cb->setGeometry(r.adjusted(0, -2, 0, 4)); cb->setChecked(k.on != 0);
            if (cb->sizeHint().width() > cb->width()) cb->resize(cb->sizeHint().width(), cb->height());   /* ours: the text whole (the template's 148 du is MS Sans Serif's width) */
            cb->setEnabled(k.live != 0); if (k.live) connect(cb, &QCheckBox::toggled, this, [this, id](bool on) { act(id, on); }); w = cb; } break;
        case PFK_RADIO: { auto *rb = new QRadioButton(QString::fromUtf8(k.text), box_); rb->setGeometry(r.adjusted(0, -2, 0, 4)); rb->setAutoExclusive(false);
            rb->setChecked(k.on != 0); rb->setEnabled(k.live != 0);
            if (k.live && !k.on) connect(rb, &QRadioButton::clicked, this, [this, id] { act(id, 1); }); w = rb; } break;
        case PFK_PUSH: { auto *b = new QPushButton(QString::fromUtf8(k.text), box_); b->setGeometry(r); b->setEnabled(k.live != 0);
            if (id == 1) b->setDefault(true);
            if (k.live) connect(b, &QPushButton::clicked, this, [this, id] { act(id, 1); }); w = b; } break;
        default: break;
        }
        if (w) { w->setObjectName(QString("hco%1").arg(id)); if (!tip.isEmpty()) w->setToolTip(k.nd ? tip + " - NOT DECODED" : tip); }
    }
    int need = 0; for (QWidget *w : box_->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) need = qMax(need, w->geometry().right() + 6);
    if (need > body()->width()) { setBodySize(QSize(need, body()->height())); box_->resize(need, box_->height()); adjustSize(); }
    box_->show();
}

void syncHstChainOpt(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after) {
    static HstChainOptDlg *d = nullptr;
    if (g_qt_scripting) return;
    if (!d) {
        d = new HstChainOptDlg(parent); d->withGL = withGL;
        QObject::connect(d, &HstChainOptDlg::changed, parent, [after] { if (after) after(); });
    }
    if (hco_idle()) {
        bool fresh = !d->isVisible();
        d->refresh();
        if (fresh) {   /* its position: NOT DECODED (ours: the top right of the window, as the program's other dialogs) */
            d->adjustSize(); d->move(parent->width() - d->width() - 8, 40); d->show(); d->raise(); }
    } else if (d->isVisible()) d->hide();
}
