#include "boltdlg.h"
#include "icons.h"
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>
#include <QToolTip>
#include <QEvent>
#include <QPalette>
#include <QApplication>
#include <cstdio>

/* a 10266 bitmap's picture (FUN_1800624f0: UIBitmap / UIBitmapButton SetTransparent + SetTransparencyColor(0xc0c0c0)): the icon pack's
   <dll>_BMPK_<id>.png (keyed), else <dll>_BMP_<id>.png with 192,192,192 made clear here. bmp > 0 mccoreres (GetCoreResourceHandle),
   < 0 mccadres (GetCADResourceHandle: 10268 / 10269) */
static QPixmap bcBitmap(int bmp) {
    if (bmp == 0) return QPixmap();
    const char *dll = bmp > 0 ? "mccoreres" : "mccadres"; int id = bmp > 0 ? bmp : -bmp;
    QPixmap k = Icons::image(QString("#file:%1_BMPK_%2.png").arg(dll).arg(id));
    if (!k.isNull()) return k;
    QPixmap p = Icons::image(QString("#file:%1_BMP_%2.png").arg(dll).arg(id));
    if (p.isNull()) return p;
    QImage im = p.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < im.height(); y++) { QRgb *row = (QRgb *)im.scanLine(y); for (int x = 0; x < im.width(); x++) if ((row[x] & 0xffffff) == 0xc0c0c0) row[x] = 0; }
    return QPixmap::fromImage(im);
}
static QString tipOf(const char *t) { QString s = QString::fromUtf8(t); int b = s.indexOf('|'); return b >= 0 ? s.mid(b + 1) : s; }   /* "text|tooltip" (MCDialog::InitializeAutoTips) */
static QString textOf(const char *t) { QString s = QString::fromUtf8(t); int b = s.indexOf('|'); return b >= 0 ? s.left(b) : s; }

BoltCircleDialog::BoltCircleDialog(QWidget *parent) : FloatDlg("Bolt Circle", parent) {
    setObjectName("boltCircle10266");
    setBodySize(chainDu(this, 0, 0, BC10266_W, BC10266_H).size());
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { bc_close(); }); });   /* the close box: OnCancel FUN_180063060 -> 100 */
    QWidget *b = body();
    for (int i = 0; i < BC10266_N; i++) {
        const BcCtl &c = BC10266[i]; if (c.hidden == 1) continue;   /* 10262 / 10263: invisible (style without WS_VISIBLE) */
        QRect r = chainDu(this, c.x, c.y, c.w, c.h); int id = c.id;
        switch (c.kind) {
        case BCK_GROUP: { auto *g = new QGroupBox(QString::fromUtf8(c.text), b); g->setGeometry(r); g->lower(); g->show(); } break;
        case BCK_BMP: { auto *l = new QLabel(b); QPixmap pm = bcBitmap(c.bmp); if (!pm.isNull()) l->setPixmap(pm); l->setGeometry(r); l->setToolTip(tipOf(c.text)); l->setObjectName(QString("boltBmp%1").arg(id)); l->show(); ctl_.insert(id, l); } break;
        case BCK_COMBO: {
            /* CSkRLCombo / CSkILCombo (CBS_DROPDOWN | CBS_AUTOHSCROLL, no CBS_SORT) with UICombobox::EnableBuddyCtl's up-down control at its
               right (UDS_ALIGNRIGHT, up = +1); the template's height includes the drop list: the edit is 12 du */
            auto *cb = new QComboBox(b); cb->setEditable(true); cb->setInsertPolicy(QComboBox::NoInsert); cb->setObjectName(QString("boltCombo%1").arg(id));
            QRect er = chainDu(this, c.x, c.y, c.w, 12); int bw = 12; cb->setGeometry(er.adjusted(0, 0, -bw, 0)); cb->show(); combo_.insert(id, cb); ctl_.insert(id, cb);
            connect(cb->lineEdit(), &QLineEdit::textEdited, this, [this, id](const QString &s) { if (filling_) return; QByteArray u = s.toUtf8(); run([id, u] { bc_combo_text(id, u.constData()); }); });
            connect(cb->lineEdit(), &QLineEdit::editingFinished, this, [this, id] { if (filling_ || !bc_is_active()) return; run([id] { bc_combo_done(id); }); });   /* CBN_KILLFOCUS */
            connect(cb, QOverload<int>::of(&QComboBox::activated), this, [this, id](int k) { if (filling_) return; run([id, k] { bc_combo_sel(id, k); }); });   /* CBN_SELCHANGE */
            for (int dir = 0; dir < 2; dir++) {
                auto *sb = new QToolButton(b); sb->setArrowType(dir ? Qt::DownArrow : Qt::UpArrow); sb->setObjectName(QString("boltSpin%1%2").arg(id).arg(dir ? "dn" : "up"));
                sb->setGeometry(er.right() - bw + 1, er.top() + (dir ? er.height() / 2 : 0), bw, er.height() / 2 + (dir ? er.height() % 2 : 0)); sb->setAutoRepeat(true); sb->show();
                spin_[dir].insert(id, sb); int d = dir ? -1 : 1;
                sb->setFocusPolicy(Qt::ClickFocus); sb->setProperty("boltSpinId", id); sb->installEventFilter(this);   /* UWM_SPINKILLFOCUS on focus out */
                connect(sb, &QToolButton::clicked, this, [this, id, d] { if (filling_) return; run([id, d] { bc_spin(id, d); }); });   /* UDN_DELTAPOS */
            }
        } break;
        case BCK_CHECK: { auto *k = new QCheckBox(textOf(c.text), b); k->setGeometry(r); k->setToolTip(tipOf(c.text)); k->setObjectName(QString("boltChk%1").arg(id)); k->show();
            btn_.insert(id, k); ctl_.insert(id, k); connect(k, &QCheckBox::clicked, this, [this, id] { if (filling_) return; run([id] { bc_click(id); }); }); } break;
        case BCK_RADIO: { auto *k = new QRadioButton(textOf(c.text), b); k->setAutoExclusive(false); k->setGeometry(r); k->setObjectName(QString("boltRad%1").arg(id)); k->show();
            btn_.insert(id, k); ctl_.insert(id, k); connect(k, &QRadioButton::clicked, this, [this, id] { if (filling_) return; run([id] { bc_click(id); }); }); } break;
        case BCK_BMPBTN: case BCK_BTN: {
            QAbstractButton *w;
            if (c.kind == BCK_BTN) {                       /* UIDialog's bitmap buttons (uictrls BITMAP c.bmp, 0xc0c0c0 clear: the icon pack's keyed copy) */
                auto *pb = new QPushButton(b); QString img = QString("#file:uictrls_BMPK_%1.png").arg(c.bmp);
                if (c.bmp && Icons::hasImage(img)) { pb->setIcon(Icons::icon(img, 40, 20)); pb->setIconSize(QSize(40, 20)); } else pb->setText(tipOf(c.text));
                pb->setAutoDefault(false); w = pb;
            }
            else { auto *tb = new QToolButton(b); QPixmap pm = bcBitmap(c.bmp); if (!pm.isNull()) { tb->setIcon(QIcon(pm)); tb->setIconSize(pm.size()); } w = tb; }
            w->setGeometry(r); w->setToolTip(tipOf(c.text)); w->setObjectName(QString("boltBtn%1").arg(id)); w->show();
            btn_.insert(id, w); ctl_.insert(id, w);
            connect(w, &QAbstractButton::clicked, this, [this, id] { if (filling_) return; run([id] { bc_click(id); }); });
        } break;
        }
    }
    refresh();
}
void BoltCircleDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void BoltCircleDialog::refresh() {
    filling_ = true;
    for (auto it = combo_.begin(); it != combo_.end(); ++it) {
        int k = bc_combo_index(it.key()); if (k < 0) continue; QComboBox *cb = it.value();
        bool same = cb->count() == bcd.nitem[k];
        for (int i = 0; same && i < bcd.nitem[k]; i++) same = cb->itemText(i) == QString::fromUtf8(bcd.item[k][i]);
        if (!same) { cb->clear(); for (int i = 0; i < bcd.nitem[k]; i++) cb->addItem(QString::fromUtf8(bcd.item[k][i])); }
        QString t = QString::fromUtf8(bcd.txt[k]); if (cb->currentText() != t) cb->setEditText(t);
        bool en = bc_ctl_enabled(it.key()); cb->setEnabled(en);
        { /* CSkRCmb / CSkICmb::OnCtlColor: enabled -> Wd_colors[CalculatorFieldBackgroundColor] (config 5050), else the combo's own */
            float rgb[3]; QPalette pal = QApplication::palette(cb);
            if (en && mc_rgb(bc_field_color(), rgb)) pal.setColor(QPalette::Base, QColor::fromRgbF(rgb[0], rgb[1], rgb[2]));
            cb->setPalette(pal); cb->lineEdit()->setPalette(pal);
        }
        for (int d = 0; d < 2; d++) if (QToolButton *sb = spin_[d].value(it.key())) sb->setEnabled(en);
    }
    for (auto it = btn_.begin(); it != btn_.end(); ++it) {
        it.value()->setEnabled(bc_ctl_enabled(it.key()));
        if (it.value()->isCheckable()) it.value()->setChecked(bc_ctl_checked(it.key()));
    }
    if (bcd.nclue != clueShown_) {                         /* ClueWnd::DisplayClue at the failed combo's window rect */
        clueShown_ = bcd.nclue; clueText_ = QString::fromUtf8(bcd.clue);
        if (QComboBox *cb = combo_.value(bcd.clue_id)) QToolTip::showText(cb->mapToGlobal(QPoint(0, cb->height() + 2)), clueText_, cb);
    }
    if (flipShown_ != bcd.flip) {                          /* FUN_1800633a0: SetBitmap(0x464 - reverse) */
        flipShown_ = bcd.flip;
        if (auto *tb = qobject_cast<QToolButton *>(btn_.value(583))) { QPixmap pm = bcBitmap(bcd.flip ? 1123 : 1124); if (!pm.isNull()) { tb->setIcon(QIcon(pm)); tb->setIconSize(pm.size()); } }
    }
    filling_ = false;
}
void BoltCircleDialog::dump() const {
    printf("    boltdlg");
    for (int i = 0; i < BC10266_N; i++) {
        const BcCtl &c = BC10266[i]; QWidget *w = ctl_.value(c.id); if (!w || c.kind == BCK_GROUP) continue;
        printf(" %d", c.id);
        if (auto *cb = qobject_cast<QComboBox *>(w)) { printf("=\"%s\"", cb->currentText().toUtf8().constData()); if (cb->count()) { printf("{"); for (int k = 0; k < cb->count(); k++) printf("%s%s", k ? "|" : "", cb->itemText(k).toUtf8().constData()); printf("}"); } }
        if (auto *ab = qobject_cast<QAbstractButton *>(w)) { if (ab->isCheckable() && ab->isChecked()) printf("*"); if (c.kind == BCK_BMPBTN && ab->icon().isNull()) printf("(nobmp)"); }
        if (auto *l = qobject_cast<QLabel *>(w)) if (l->pixmap().isNull()) printf("(nobmp)");
        if (!w->isEnabled()) printf("(grey)");
    }
    printf(" flip %d", flipShown_);
    if (!clueText_.isEmpty()) printf(" clue \"%s\"", clueText_.toUtf8().constData());
    for (int id : { 740, 741, 10265, 10267, 10266 }) if (QComboBox *cb = combo_.value(id)) printf(" bg%d=%s", id, cb->lineEdit()->palette().color(QPalette::Base).name().toUtf8().constData());
    for (int id : { 1, 12321, 9 }) if (QAbstractButton *ab = btn_.value(id)) printf(" btn%d=%s", id, ab->icon().isNull() ? "text" : "bmp");
    printf("\n");
}
bool BoltCircleDialog::testSet(const QString &key, const QString &v) {
    if (!isVisible()) return false;
    if (key == "click") { QAbstractButton *w = btn_.value(v.toInt()); if (!w || !w->isEnabled()) return false; w->click(); return true; }
    int id = v.section(':', 0, 0).toInt(); QComboBox *cb = combo_.value(id);
    if (key == "combo") { if (!cb || !cb->isEnabled()) return false; cb->setEditText(v.section(':', 1)); emit cb->lineEdit()->textEdited(cb->currentText()); emit cb->lineEdit()->editingFinished(); return true; }
    if (key == "sel") { int k = v.section(':', 1).toInt(); if (!cb || !cb->isEnabled() || k < 0 || k >= cb->count()) return false; cb->setCurrentIndex(k); emit cb->activated(k); return true; }
    if (key == "spinkf") { QToolButton *sb = spin_[0].value(id); if (!sb || !sb->isEnabled()) return false; sb->setFocus(); QEvent fo(QEvent::FocusOut); eventFilter(sb, &fo); return true; }
    if (key == "spin") { QToolButton *sb = spin_[v.section(':', 1) == "dn" ? 1 : 0].value(id); if (!sb || !sb->isEnabled()) return false; sb->click(); return true; }
    return false;
}
bool BoltCircleDialog::eventFilter(QObject *o, QEvent *e) {
    if (e->type() == QEvent::FocusOut && !filling_) { QVariant v = o->property("boltSpinId"); if (v.isValid()) { int id = v.toInt(); run([id] { bc_spin_killfocus(id); }); } }   /* FUN_180063700 */
    return FloatDlg::eventFilter(o, e);
}
