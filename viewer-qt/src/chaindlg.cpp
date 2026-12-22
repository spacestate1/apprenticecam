#include "retire.h"
#include "textfit.h"
#include "chaindlg.h"
#include "icons.h"
#include <QWindow>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QAbstractButton>
#include <QPushButton>
#include <QCheckBox>
#include <QRadioButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QGroupBox>
#include <QToolTip>
#include <QStyle>
#include <QHelpEvent>
#include <QFontMetrics>
#include <QFileDialog>
#include <QListWidget>
#include <QApplication>
#include "homedlg.h"
extern "C" {
#include "drill_sort.h"
}
#include <cmath>
#include <cstdio>
#include <cstdlib>

/* dialog units -> pixels as Windows' MapDialogRect does for a DS_SETFONT dialog: x * the base unit width / 4, y * the
   base unit height / 8. The templates' font is MS Shell Dlg 8, whose base units at 96 dpi are 6 x 13 px (mcamui BS_DX 1.5 /
   BS_DY 1.625, the same values); Qt's measured line height for the UI font (Noto Sans 13 px: 18 px with its line gap)
   would make the 428-unit expanded Chaining dialog taller than the window, so these dialogs use the template's units */
/* the templates' font itself: MS Shell Dlg 8 pt = 11 px at 96 dpi (the UI font's family, which the base units above fit) */
/* ---- ours (threadmill-ui3): the Drill Point Selection / Sorting pictures with no icon pack (default icons), drawn here - never
   Mastercam's bitmaps: the same idea at the bitmap's size. Pack bitmaps keyed 0xc0c0c0 (the dialogs' SetTransparencyColor) */
static QPixmap keyedPack(int id) {
    QImage im = Icons::image(QString("#file:mcmillres_BMPK_%1.png").arg(id)).toImage();
    if (im.isNull()) {
        im = Icons::image(QString("#file:mcmillres_BMP_%1.png").arg(id)).toImage(); if (im.isNull()) return QPixmap();
        im = im.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < im.height(); y++) { QRgb *row = (QRgb *)im.scanLine(y); for (int x = 0; x < im.width(); x++) if ((row[x] & 0xffffff) == 0xc0c0c0) row[x] = 0; }
    }
    return QPixmap::fromImage(im);
}
static void genPlus(QPainter &g, QPointF c, double r, const QColor &col) { g.setPen(QPen(col, 2)); g.drawLine(c - QPointF(r, 0), c + QPointF(r, 0)); g.drawLine(c - QPointF(0, r), c + QPointF(0, r)); }
/* a sort method's picture: sample points sorted by core drill_sort_run (the decoded sorts, drill_sort.h) and joined in their order, the
   first point red - 2D: a 4 x 3 grid; Rotary: two rings of four about the centre; Cross: points around a cylinder seen at a slant */
static QPixmap genSortPic(int method, int w, int h) {
    DsPt pt[16]; int n = 0; DsOpt o{}; o.method = method;
    auto add = [&](double x, double y, double z) { DsPt &q = pt[n]; q.x = x; q.y = y; q.z = z; q.id = n; q.w[0] = x; q.w[1] = y; q.w[2] = z; n++; };
    const int fam = method >= DSORT_CROSS ? 2 : method >= DSORT_ROT ? 1 : 0;
    if (fam == 0) { for (int j = 0; j < 3; j++) for (int i = 0; i < 4; i++) add(i, j, 0); o.start[0] = 0; o.start[1] = 0; }
    else if (fam == 1) { for (int r = 1; r <= 2; r++) for (int a = 0; a < 4; a++) add(r * std::cos(a * M_PI / 2 + (r == 2 ? M_PI / 4 : 0)), r * std::sin(a * M_PI / 2 + (r == 2 ? M_PI / 4 : 0)), 0); }
    else { o.axis = 0; for (int i = 0; i < 3; i++) for (int a = 0; a < 4; a++) add(i, std::cos(a * M_PI / 3), std::sin(a * M_PI / 3)); o.start[0] = pt[0].x; o.start[1] = pt[0].y; o.start[2] = pt[0].z; }
    drill_sort_run(pt, n, &o, 1e-4);
    auto map = [&](const DsPt &q) {   /* to the picture: 2D / rotary plan, cross oblique */
        double u = q.x, v = q.y;
        if (fam == 2) { u = q.y + q.x * 0.45; v = q.z - q.x * 0.3; }   /* the cylinder about X seen from its end, slanted */
        return QPointF(u, v); };
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (int i = 0; i < n; i++) { QPointF m = map(pt[i]); x0 = std::min(x0, m.x()); x1 = std::max(x1, m.x()); y0 = std::min(y0, m.y()); y1 = std::max(y1, m.y()); }
    const double pad = 6, sc = std::min((w - 2 * pad) / std::max(1e-6, x1 - x0), (h - 2 * pad) / std::max(1e-6, y1 - y0));
    const double ox = (w - (x1 - x0) * sc) / 2, oy = (h - (y1 - y0) * sc) / 2;
    auto P = [&](const DsPt &q) { QPointF m = map(q); return QPointF(ox + (m.x() - x0) * sc, h - (oy + (m.y() - y0) * sc)); };
    QPixmap pm(w, h); pm.fill(Qt::transparent); QPainter g(&pm); g.setRenderHint(QPainter::Antialiasing);
    if (fam == 2) {   /* the cylinder: its two end arcs */
        g.setPen(QPen(QColor(40, 150, 170), 1)); for (int i : { 0, 2 }) { QPainterPath a; for (int k = 0; k <= 12; k++) { double f = k * M_PI / 12;
            DsPt q{}; q.x = i; q.y = std::cos(f); q.z = std::sin(f); QPointF m = P(q); if (!k) a.moveTo(m); else a.lineTo(m); } g.drawPath(a); }
    }
    g.setPen(QPen(QColor(20, 20, 20), 1));
    for (int i = 1; i < n; i++) g.drawLine(P(pt[i - 1]), P(pt[i]));
    if (n >= 2) { QPointF a = P(pt[0]), b = P(pt[1]), d = b - a; double l = std::hypot(d.x(), d.y());
        if (l > 1e-6) { d /= l; QPointF m = a + d * std::min(l * 0.6, 9.0), nrm(-d.y(), d.x()); QPolygonF t; t << m << m - d * 5 + nrm * 3 << m - d * 5 - nrm * 3; g.setBrush(QColor(20, 20, 20)); g.drawPolygon(t); g.setBrush(Qt::NoBrush); } }
    for (int i = n - 1; i >= 0; i--) genPlus(g, P(pt[i]), 3, i == 0 ? QColor(220, 30, 30) : QColor(30, 120, 120));
    return pm;
}
/* the manual pick button's picture (Mastercam: bitmap 2436, a pointer): an arrow pointer */
static QPixmap genPointer(int w, int h) {
    QPixmap pm(w, h); pm.fill(Qt::transparent); QPainter g(&pm); g.setRenderHint(QPainter::Antialiasing);
    const double s = std::min(w, h) / 16.0; g.translate(w / 2.0 - 5 * s, h / 2.0 - 7 * s); g.scale(s, s);
    QPolygonF a; a << QPointF(0, 0) << QPointF(0, 13) << QPointF(3.2, 10) << QPointF(5.6, 15) << QPointF(7.4, 14.2) << QPointF(5, 9.4) << QPointF(9.2, 9.4);
    g.setPen(QPen(QColor(20, 20, 20), 1.0 / s * 0.9)); g.setBrush(Qt::white); g.drawPolygon(a);
    return pm;
}
/* the pattern's position picture (Mastercam: bitmap 283): a target - a circle in quarters */
static QPixmap genTarget(int w, int h) {
    QPixmap pm(w, h); pm.fill(Qt::transparent); QPainter g(&pm); g.setRenderHint(QPainter::Antialiasing);
    const double r = std::min(w, h) / 2.0 - 2; const QPointF c(w / 2.0, h / 2.0); QRectF b(c.x() - r, c.y() - r, 2 * r, 2 * r);
    g.setPen(Qt::NoPen); g.setBrush(QColor(70, 110, 170)); g.drawPie(b, 0, 90 * 16); g.drawPie(b, 180 * 16, 90 * 16);
    g.setBrush(QColor(235, 238, 242)); g.drawPie(b, 90 * 16, 90 * 16); g.drawPie(b, 270 * 16, 90 * 16);
    g.setPen(QPen(QColor(40, 50, 60), 1)); g.setBrush(Qt::NoBrush); g.drawEllipse(b);
    return pm;
}
/* the title bar's expand / contract icon (Mastercam: uictrls icons 7021 / 7022): an arrow down / up */
static void genExpandArrow(QPainter &p, const QRect &r, bool up) {
    p.save(); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(QColor(60, 70, 80), 1)); p.setBrush(QColor(235, 238, 242)); p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
    const double cx = r.center().x() + 0.5, t = r.top() + 3, b = r.bottom() - 2;
    QPolygonF a; if (up) a << QPointF(cx, t) << QPointF(cx + 5, t + 6) << QPointF(cx + 2, t + 6) << QPointF(cx + 2, b) << QPointF(cx - 2, b) << QPointF(cx - 2, t + 6) << QPointF(cx - 5, t + 6);
    else a << QPointF(cx, b) << QPointF(cx + 5, b - 6) << QPointF(cx + 2, b - 6) << QPointF(cx + 2, t) << QPointF(cx - 2, t) << QPointF(cx - 2, b - 6) << QPointF(cx - 5, b - 6);
    p.setBrush(QColor(40, 70, 150)); p.drawPolygon(a); p.restore();
}

static void dlg_font(QWidget *w) {                       /* the window and its controls (the ribbon theme's style sheet stops the inheritance) */
    QFont f = TextFit::dialogFont(w->font()); w->setFont(f);
    for (QWidget *c : w->findChildren<QWidget *>()) c->setFont(f);
}
QRect chainDu(const QWidget *, int x, int y, int wd, int h) {
    const double bx = 6, by = 13;
    return QRect((int)lround(x * bx / 4), (int)lround(y * by / 8), (int)lround(wd * bx / 4), (int)lround(h * by / 8));
}

/* ------------------------------------------------------------------------------------------------ FloatDlg */
/* mcamui's chaining windows are nuklear windows inside the main window (NK_WINDOW_BORDER | TITLE | MOVABLE | CLOSABLE):
   here a tool window of the main window with a drawn title strip, so the UIVertDialog title-bar icon can be clicked */
FloatDlg::FloatDlg(const QString &title, QWidget *parent) : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint), title_(title) {
    setWindowTitle(title);
    setObjectName("floatDlg");
    setAttribute(Qt::WA_ShowWithoutActivating);         /* the graphics view keeps the keyboard (Esc / Enter) */
    dlg_font(this);
    body_ = new QWidget(this);
    body_->move(1, titleH());
    setMouseTracking(true);
}
int FloatDlg::titleH() const { return QFontMetrics(font()).height() + 10; }
void FloatDlg::setTitleIcon(const QString &icon, const QString &tip) { icon_ = icon; iconTip_ = tip; update(); }
void FloatDlg::setBodySize(QSize s) { body_->setGeometry(1, titleH(), s.width(), s.height()); setFixedSize(s.width() + 2, s.height() + titleH() + 4); }
QRect FloatDlg::iconRect() const { int h = titleH(); return QRect(6, (h - 16) / 2, 16, 16); }
QRect FloatDlg::closeRect() const { int h = titleH(); return QRect(width() - h + 4, 4, h - 8, h - 8); }
void FloatDlg::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), palette().window());
    int h = titleH();
    p.fillRect(QRect(0, 0, width(), h), palette().window().color().darker(108));
    p.setPen(QColor(150, 156, 165)); p.drawRect(rect().adjusted(0, 0, -1, -1)); p.drawLine(0, h - 1, width(), h - 1);
    int tx = 8;
    if (!icon_.isEmpty()) {                             /* the title-bar icon (no icon pack image: an outline, as mcamui) */
        QRect ir = iconRect();
        if (Icons::hasImage(icon_)) p.drawPixmap(ir, Icons::icon(icon_, 16, 16).pixmap(16, 16));
        else if (icon_.endsWith("uictrls_ICO_7021.png") || icon_.endsWith("uictrls_ICO_7022.png")) genExpandArrow(p, ir, icon_.endsWith("7022.png"));   /* ours, no pack */
        else { p.setPen(QColor(90, 90, 90)); p.drawRect(ir.adjusted(0, 0, -1, -1)); }
        tx = ir.right() + 8;
    }
    p.setPen(palette().windowText().color());
    p.drawText(QRect(tx, 0, width() - tx - h, h), Qt::AlignLeft | Qt::AlignVCenter, title_);
    if (!closable_) return;
    QRect cr = closeRect();                             /* the close box */
    p.setPen(QPen(QColor(90, 90, 90), 1.5)); p.drawLine(cr.topLeft() + QPoint(3, 3), cr.bottomRight() - QPoint(3, 3)); p.drawLine(cr.topRight() + QPoint(-3, 3), cr.bottomLeft() + QPoint(3, -3));
}
void FloatDlg::mousePressEvent(QMouseEvent *e) {
    QPoint p = e->position().toPoint();
    if (e->button() != Qt::LeftButton || p.y() >= titleH()) return;
    if (!icon_.isEmpty() && iconRect().contains(p)) return;          /* taken on release */
    if (closable_ && closeRect().contains(p)) return;
    /* the compositor moves the window (Wayland ignores a client's move() of its own top-level window); the manual drag
       below stays for platforms without a system move */
    if (windowHandle() && windowHandle()->startSystemMove()) return;
    dragging_ = true; dragOff_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
}
void FloatDlg::mouseMoveEvent(QMouseEvent *e) { if (dragging_) move(e->globalPosition().toPoint() - dragOff_); }
void FloatDlg::mouseReleaseEvent(QMouseEvent *e) {
    QPoint p = e->position().toPoint();
    if (dragging_) { dragging_ = false; return; }
    if (!icon_.isEmpty() && iconRect().contains(p)) { emit iconClicked(); return; }   /* OnSysCommand: toggles (358) */
    if (closable_ && closeRect().contains(p)) emit closeClicked();
}
bool FloatDlg::event(QEvent *e) {
    if (e->type() == QEvent::ToolTip && !icon_.isEmpty()) {          /* hover tooltip m_expand / m_collapse */
        auto *he = static_cast<QHelpEvent *>(e);
        if (iconRect().contains(he->pos())) { QToolTip::showText(he->globalPos(), iconTip_, this); return true; }
    }
    return QWidget::event(e);
}

/* ------------------------------------------------------------------------------------------------ the buttons */
/* the Chaining dialog's CMFCButtons as mcamui draws them (chain_dlg_body): fill rgb(196,222,246) pressed (a mode / toggle
   that is on), rgb(229,241,251) hovered when live, else rgb(240,240,240); border rgb(86,157,229) pressed, else
   rgb(173,173,173); the mccoreres bitmap inside (2 px in, aspect kept, faded when not live) or the caption; tooltip = the
   template's text (these colours are this program's: the BCGP visual manager's are NOT DECODED) */
class ChainButton : public QAbstractButton {
public:
    ChainButton(const ChCtl *c, QWidget *parent) : QAbstractButton(parent), c_(c) { setToolTip(QString::fromUtf8(c->text)); setMouseTracking(true); setAttribute(Qt::WA_Hover); }
    bool on = false;
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        bool live = isEnabled(), hov = underMouse();
        QRectF b = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(on ? QColor(86, 157, 229) : QColor(173, 173, 173));
        p.setBrush(on ? QColor(196, 222, 246) : hov && live ? QColor(229, 241, 251) : QColor(240, 240, 240));
        p.drawRoundedRect(b, 2, 2);
        if (c_->bmp > 0) {
            QString nm = QString("#file:mccoreres_BMP_%1.png").arg(c_->bmp);
            QRect ir = rect().adjusted(2, 2, -2, -2);
            QPixmap pm = Icons::hasImage(nm) ? Icons::icon(nm, ir.width(), ir.height()).pixmap(ir.size(), live ? QIcon::Normal : QIcon::Disabled)
                                             : Icons::fallback(QString::fromUtf8(c_->text), ir.width(), ir.height());   /* no pack: the label's pictogram, else the caption below */
            if (pm.isNull() && !Icons::hasImage(nm)) { p.setPen(live ? QColor(30, 30, 30) : QColor(160, 160, 160)); p.drawText(rect(), Qt::AlignCenter, QString::fromUtf8(c_->text)); return; }
            if (!live && !Icons::hasImage(nm)) { QPixmap f(pm.size()); f.fill(Qt::transparent); QPainter fp(&f); fp.setOpacity(80 / 255.0); fp.drawPixmap(0, 0, pm); fp.end(); pm = f; }
            if (!pm.isNull()) { QSize s = pm.size().scaled(ir.size(), Qt::KeepAspectRatio); p.drawPixmap(QRect(ir.x() + (ir.width() - s.width()) / 2, ir.y() + (ir.height() - s.height()) / 2, s.width(), s.height()), pm); }
        } else {
            p.setPen(live ? QColor(30, 30, 30) : QColor(160, 160, 160));
            p.drawText(rect(), Qt::AlignCenter, QString::fromUtf8(c_->text));
        }
    }
private:
    const ChCtl *c_;
};

/* ------------------------------------------------------------------------------------------------ Chaining (6464 / 1058) */
/* mccore CChainDlg: core_ui cui_chain.c has the templates (CH_6464 collapsed / CH_1058 expanded, with every citation),
   the handlers (chain_act), FUN_1801f00d0's enabling (chain_ctl_live) and the pressed states (chain_ctl_on). The title
   icon = UIVertDialog's (uictrls UpdateIcon: icon 7021 collapsed / 7022 expanded); a click toggles (358), the tooltip is
   opmanres 7020 "Expand dialog" / 7021 "Contract dialog". */
ChainDialog::ChainDialog(QWidget *parent) : FloatDlg("Chaining", parent) {
    connect(this, &FloatDlg::iconClicked, this, [this] { emit act(358); });
    rebuild();
}
void ChainDialog::rebuild() {
    for (auto &k : ctls_) retireWidget(k.w);           /* retire.h */
    ctls_.clear();
    exp_ = chain_dlg_exp != 0;
    int n, h; const ChCtl *tab = chain_dlg_template(&n, &h); tmpl_ = tab;
    if (chain_dlg_icon()) setTitleIcon(exp_ ? "#file:uictrls_ICO_7022.png" : "#file:uictrls_ICO_7021.png", exp_ ? "Contract dialog" : "Expand dialog");
    else setTitleIcon(QString(), QString());             /* UIVertDialog::ShowExpandButton(+0x17f8 == 0): none in Solids mode (6518) */
    setBodySize(chainDu(this, 0, 0, 143, h).size());     /* FUN_1801f06d0 re-creates the dialog from 1058 / 6464 */
    QWidget *b = body();
    for (int i = 0; i < n; i++) {                        /* group boxes first: the controls inside draw over them */
        const ChCtl *k = &tab[i];
        if (k->bmp != -3) continue;
        auto *g = new QGroupBox(QString::fromUtf8(k->text), b); g->setGeometry(chainDu(this, k->x, k->y, k->w, k->h)); g->show();
        ctls_.push_back({ k, g });
    }
    for (int i = 0; i < n; i++) {
        const ChCtl *k = &tab[i]; QWidget *w = nullptr;
        if (k->bmp == -3) continue;
        int id = k->id;
        if (k->bmp == -2) {                              /* combo 538: the Window / Polygon selection mode */
            auto *c = new QComboBox(b); for (int m = 0; m < 5; m++) c->addItem(QString::fromUtf8(CH_WIN_MODES[m]));
            connect(c, QOverload<int>::of(&QComboBox::activated), this, [](int ix) { win_sel_mode = ix + 1; });
            w = c;
        } else if (k->bmp == -4) {                       /* Wait: a check box */
            auto *c = new QCheckBox(QString::fromUtf8(k->text), b);
            connect(c, &QCheckBox::clicked, this, [this, c](bool v) { if ((int)v != chain_wait) emit act(540); else c->setChecked(chain_wait); });
            w = c;
        } else if (k->bmp == -1) {                       /* C-plane / 3D radio group (DDX_Radio 1482, +0x17e0 = !chain_plane_filter); Solids mode Face 3041 / 3D 1499 (+0x17e4) */
            auto *r = new QRadioButton(QString::fromUtf8(k->text), b); r->setAutoExclusive(false);
            connect(r, &QRadioButton::clicked, this, [this, id] { int on = chain_radio_on(id); if (!on) emit act(id); else refresh(); });
            w = r;
        } else {
            auto *bt = new ChainButton(k, b);
            connect(bt, &QAbstractButton::clicked, this, [this, id] { emit act(id); });
            w = bt;
        }
        QRect g = chainDu(this, k->x, k->y, k->w, k->h);
        if (k->bmp == -1 || k->bmp == -4) g.setWidth(qMax(g.width(), w->sizeHint().width()));   /* the Qt indicator + text may be wider than the template's box: not clipped */
        w->setGeometry(g); w->show();
        ctls_.push_back({ k, w });
    }
    built_ = true;
    dlg_font(this);
    refresh();
}
void ChainDialog::refresh() {
    if ((chain_dlg_exp != 0) != exp_ || chain_dlg_template(nullptr, nullptr) != tmpl_) { rebuild(); return; }   /* 1058 / 6464 / 6518 */
    for (auto &k : ctls_) {
        int id = k.c->id;
        if (k.c->bmp == -3) continue;
        if (k.c->bmp == -2) { auto *c = static_cast<QComboBox *>(k.w); c->setCurrentIndex(win_sel_mode >= 1 && win_sel_mode <= 5 ? win_sel_mode - 1 : 0); continue; }
        k.w->setEnabled(chain_ctl_live(id) != 0);
        if (k.c->bmp == -4) { static_cast<QCheckBox *>(k.w)->setChecked(chain_wait != 0); continue; }
        if (k.c->bmp == -1) { static_cast<QRadioButton *>(k.w)->setChecked(chain_radio_on(id) != 0); continue; }
        auto *bt = static_cast<ChainButton *>(k.w); bt->on = chain_ctl_on(id) != 0; bt->update();
    }
}
bool ChainDialog::testClick(int id) {
    if (id == 358) { emit iconClicked(); return true; }
    for (auto &k : ctls_) if (k.c->id == id && k.c->bmp != -3 && k.c->bmp != -2) {
        if (!k.w->isEnabled()) return false;
        if (auto *ab = qobject_cast<QAbstractButton *>(k.w)) { ab->click(); return true; }
    }
    return false;
}
void ChainDialog::dump() const {
    printf("    chaining dialog %s %dx%d:", tmpl_ == CH_6518 ? "6518" : exp_ ? "1058" : "6464", width(), height());
    for (auto &k : ctls_) {
        if (k.c->bmp == -3) { printf(" [%s]", k.c->text); continue; }
        if (k.c->bmp == -2) { printf(" %d=%s", k.c->id, static_cast<QComboBox *>(k.w)->currentText().toUtf8().constData()); continue; }
        bool on = k.c->bmp == -4 || k.c->bmp == -1 ? static_cast<QAbstractButton *>(k.w)->isChecked() : static_cast<ChainButton *>(k.w)->on;
        printf(" %d%s%s", k.c->id, k.w->isEnabled() ? "" : "-", on ? "*" : "");
    }
    printf("\n");
}

/* ------------------------------------------------------------------------------------------------ Pick Reference Face (134) */
/* mcgeomsldres dialog 134 (118 x 49 dialog units), SRefFaceDlg (core_ui cui_sldchain.c SREF_134, with the citations):
   273 Other face (FUN_18005d690 -> sld_ref_other), OK (sld_ref_ok), Help greyed (Mastercam's help file). Modeless
   (CBCGPDialog::Create) with the Chaining dialog hidden (show_chain_dlg('\0'), FUN_1800a0dd0); its position is NOT
   DECODED: where the Chaining dialog stands. No close box (the template has no system menu style in the export). */
RefFaceDialog::RefFaceDialog(QWidget *parent) : FloatDlg("Pick Reference Face", parent) {
    setClosable(false);
    setBodySize(chainDu(this, 0, 0, 118, 49).size());
    for (int i = 0; i < SREF_134_N; i++) {
        const ChCtl *k = &SREF_134[i]; int id = k->id;
        auto *p = new QPushButton(QString::fromUtf8(k->text), body()); p->setGeometry(chainDu(this, k->x, k->y, k->w, k->h));
        p->setEnabled(id != 9);
        connect(p, &QAbstractButton::clicked, this, [this, id] { emit act(id); });
        b_.push_back({ id, p });
    }
    dlg_font(this);
}
bool RefFaceDialog::testClick(int id) { for (auto &x : b_) if (x.first == id && x.second->isEnabled()) { x.second->click(); return true; } return false; }

/* ------------------------------------------------------------------------------------------------ Fillet - Surface Options (1111) */
/* mccadres dialog 1111 (143 x 254 dialog units; core_ui FILOPT_1111 from tools/pe_dialogs.py), CFilSurfOptDlg: every state and enable rule
   is core_ui's (cui_srftrim.c filopt_*, with the citations); this window shows them and hands the clicks over. The close box = IDCANCEL
   (the template has no Cancel button; its style 0x80c800c0 carries WS_SYSMENU); Help greyed (NOT PORTED). The position (DAT_1806a4850,
   kept by OK) NOT kept here: the right-hand edge (ours, as the Plane Selection dialog). */
FilOptDialog::FilOptDialog(QWidget *parent) : FloatDlg("Fillet - Surface Options", parent) {
    setObjectName("filOpt1111");
    setBodySize(chainDu(this, 0, 0, 143, 254).size());
    QWidget *b = body();
    for (const BsCtl *k = FILOPT_1111; k->text; k++) {
        QRect r = chainDu(this, k->x, k->y, k->w, k->h); QString t = QString::fromUtf8(k->text); unsigned id = k->id;
        switch (k->cls) {
        case 8: { auto *g = new QGroupBox(t, b); g->setGeometry(r); g->lower(); g->show(); } break;
        case 0: { auto *l = new QLabel(t, b); l->setGeometry(r); l->show(); } break;
        case 2: {
            edit_ = new QLineEdit(b); edit_->setGeometry(r); edit_->setObjectName(QString("filOptEdit%1").arg(id)); edit_->show();
            connect(edit_, &QLineEdit::editingFinished, this, [this] { if (filling_ || !filopt_open) return; emit edited(edit_->text()); });   /* EN_KILLFOCUS */
        } break;
        case 1: case 5: case 9: {
            QAbstractButton *w;
            if (k->cls == 9) { auto *c = new QCheckBox(t, b); w = c; } else if (k->cls == 5) { auto *rb = new QRadioButton(t, b); rb->setAutoExclusive(false); w = rb; }
            else { auto *p = new QPushButton(t, b); w = p; if (id == 1) p->setDefault(true); }
            w->setGeometry(r); w->setObjectName(QString("filOptBtn%1").arg(id)); w->show();
            if (k->cls == 9 && k->h > 10) {              /* 3029's style 0x50012003 has BS_MULTILINE: the text wraps in its 20 du; QCheckBox
                                                            cannot, so the box keeps the indicator and a word-wrapped label (a click on it
                                                            clicks the box) carries the text */
                w->setText(QString()); int ind = w->style()->pixelMetric(QStyle::PM_IndicatorWidth) + w->style()->pixelMetric(QStyle::PM_CheckBoxLabelSpacing);
                auto *l = new QLabel(t, b); l->setWordWrap(true); l->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
                l->setGeometry(r.adjusted(ind, 0, 0, 0)); l->setObjectName(QString("filOptLbl%1").arg(id)); l->show();
                w->setGeometry(r.x(), r.y(), ind, r.height());
                l->installEventFilter(this); lbl_.insert(l, w);
            }
            btn_.insert(id, w);
            connect(w, &QAbstractButton::clicked, this, [this, id] { if (filling_) return; emit act((int)id); });
        } break;
        }
    }
    dlg_font(this);
}
bool FilOptDialog::eventFilter(QObject *o, QEvent *e) {
    QAbstractButton *w = lbl_.value(o);
    if (w && e->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton && w->isEnabled()) { w->click(); return true; }
    return FloatDlg::eventFilter(o, e);
}
void FilOptDialog::refresh() {
    filling_ = true;
    for (auto it = btn_.begin(); it != btn_.end(); ++it) {
        QAbstractButton *w = it.value(); unsigned id = it.key();
        if (w->isCheckable()) w->setChecked(filopt_ctl_val(id) != 0);
        w->setEnabled(filopt_enabled(id) != 0);
    }
    for (auto it = lbl_.begin(); it != lbl_.end(); ++it) static_cast<QWidget *>(it.key())->setEnabled(it.value()->isEnabled());
    if (edit_ && upd_ != filopt_upd) { upd_ = filopt_upd; edit_->setText(QString::fromUtf8(filopt_text)); }
    if (filopt_errtip[0] && edit_ && isVisible()) QToolTip::showText(edit_->mapToGlobal(QPoint(0, edit_->height())), QString::fromUtf8(filopt_errtip), edit_);   /* UIErrorTip */
    filling_ = false;
}
void FilOptDialog::dump() const {
    printf("    filoptdlg \"%s\":", windowTitle().toUtf8().constData());
    for (const BsCtl *k = FILOPT_1111; k->text; k++) {
        if (k->cls == 2 && edit_) printf(" %u=\"%s\"", k->id, edit_->text().toUtf8().constData());
        QAbstractButton *w = btn_.value(k->id); if (!w) continue;
        printf(" %u%s%s", k->id, w->isCheckable() ? (w->isChecked() ? "=1" : "=0") : "", w->isEnabled() ? "" : "(grey)");
    }
    printf("\n");
}
bool FilOptDialog::testSet(const QString &key, const QString &v) {
    if (!isVisible()) return false;
    if (key == "edit") { if (!edit_) return false; edit_->setText(v); emit edit_->editingFinished(); return true; }
    QAbstractButton *w = btn_.value(key.toUInt()); if (!w || !w->isEnabled()) return false;
    w->click(); return true;
}

/* ------------------------------------------------------------------------------------------------ Drill Point Selection (2300) */
/* mcmillres dialog 2300 (152 x 434 dialog units), the CDrillPtSelection dialog that mcmill tp_pt_mgr (decomp/mcmill_all.c
   @18007a6c0) runs during point picking (FUN_18008b0d0: get_event with mask 0x200 and an empty prompt until OK; the
   picked points are drawn in colour 0xe, FUN_18006c980(op, 0xe), and back to the background colour after). Controls
   and texts from the template; DDX (FUN_18008b700): Mask on Arc diameter 0x175 / tolerance 0x177, the Pattern edits
   0x15d .. 0x16e. Live here: the manual picks (2954, the default: each pick adds its point - an arc gives its centre),
   Unselect (3244, the last point), Unselect all (3245), OK, Sorting..., Last (core_ui drill_last), Mask on Arc + its Tolerance (core_ui drill_mask_begin;
   formats/drill_point_manager.md 5), Entities / Window Points (core_ui drill_ents_begin). Greyed (not ported): Automatic, Subprograms..., Edit..., Pattern / Create points, Grid, Bolt Circle and their edits,
   Help. The manual button's image: SetButtonBitmaps (below). Collapsed / expanded: DrillDialog::rebuild. */
DrillDialog::DrillDialog(QWidget *parent) : FloatDlg("Drill Point Selection", parent) {
    connect(this, &FloatDlg::iconClicked, this, [this] { drill_dlg_toggle(); rebuild(); emit changed(); });   /* OnExpandBtn @18008c6b0 */
    rebuild();
}
/* collapsed = mcmillres 277 (152 x 236), expanded = 2300 (152 x 434): CDrillPtSelection::newDialog @18008e050 takes 0x115 / 0x8fc by +0xc650
   (core_ui drill_dlg_exp). The upper half is the same in both; 277 has the six buttons at x 12 / 75 and OK / Help at y 211. The title icon
   and its tooltip are UIVertDialog's, as the Chaining dialog's (SetState(+0xc650 != 0)). The manual button 2954 (UIBitmapCheckbox +0xa118)
   and the expanded form's Pattern position button 344 (+0xb690) show mcmillres bitmap 0x984 (2436), transparent colour 0xc0c0c0, and the
   static 3010 (+0xb438) bitmap 0x11b (283): SetButtonBitmaps @18008d5e0. */
void DrillDialog::rebuild() {
    for (QObject *o : body()->children()) if (auto *w = qobject_cast<QWidget *>(o)) retireWidget(w);
    exp_ = drill_dlg_exp != 0;
    setTitleIcon(exp_ ? "#file:uictrls_ICO_7022.png" : "#file:uictrls_ICO_7021.png", exp_ ? "Contract dialog" : "Expand dialog");
    setBodySize(chainDu(this, 0, 0, 152, exp_ ? 434 : 236).size());
    QWidget *b = body();
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    auto group = [&](int x, int y, int w, int h) { auto *g = new QGroupBox(b); g->setGeometry(R(x, y, w, h)); return g; };
    auto btn = [&](int x, int y, int w, int h, const char *t, bool live) { auto *p = new QPushButton(t, b); p->setGeometry(R(x, y, w, h)); p->setEnabled(live); return p; };
    auto stat = [&](int x, int y, int w, int h, const char *t) { auto *l = new QLabel(t, b); l->setGeometry(R(x, y, w, h)); l->setEnabled(false); };
    auto edit = [&](int x, int y, int w, int h) { auto *e = new QLineEdit(b); e->setGeometry(R(x, y, w, h)); e->setEnabled(false); return e; };
    auto radio = [&](int x, int y, int w, int h, const char *t, bool on) { auto *r = new QRadioButton(t, b); r->setGeometry(R(x, y, w, h)); r->setAutoExclusive(false); r->setChecked(on); r->setEnabled(false); };
    auto bmp = [&](QAbstractButton *p) { const QString nm = "#file:mcmillres_BMP_2436.png"; p->setText(QString());
        if (Icons::hasImage(nm)) p->setIcon(Icons::icon(nm, 16, 16)); else p->setIcon(QIcon(genPointer(16, 16))); };   /* no pack: ours (genPointer) */
    group(14, 78, exp_ ? 121 : 119, 69);
    { auto *m = btn(42, 7, 60, 14, " ", true); m->setCheckable(true); m->setChecked(true); m->setToolTip("Manual"); bmp(m); }   /* 2954: manual picking (active; tip 0xa7b) */
    auto_ = btn(42, 25, 60, 14, "Automatic", true);   /* 2955 OnAutomaticPb @18008c180 (core_ui drill_auto_begin: three point picks, FUN_18006e0e0) */
    connect(auto_, &QAbstractButton::clicked, this, [this] { drill_auto_begin(); emit changed(); });
    ents_ = btn(42, 43, 60, 14, "Entities", true); win_ = btn(42, 62, 60, 14, "Window Points", true);   /* OnEntitiesPb / OnWindowPtsPb (core_ui drill_ents_begin;
                                                                                                          Enter ends the Entities selection) */
    connect(ents_, &QAbstractButton::clicked, this, [this] { drill_ents_begin(0); emit changed(); });
    connect(win_, &QAbstractButton::clicked, this, [this] { drill_ents_begin(1); emit changed(); });
    mask_ = btn(42, 88, 60, 14, "Mask on Arc", true);   /* OnMaskOnArcPb (core_ui drill_mask_begin; Enter ends the arc selection) */
    connect(mask_, &QAbstractButton::clicked, this, [this] { drill_mask_begin(); emit changed(); });
    stat(28, 112, 45, 8, "Diameter:"); dia_ = edit(78, 109, 40, 14); stat(28, 130, 45, 8, "Tolerance:"); tol_ = edit(78, 127, 40, 14);   /* 0x2308 / 0x3100 (MCReal; DDX FUN_18008b700) */
    tol_->setEnabled(true); connect(tol_, &QLineEdit::editingFinished, this, [this] { bool ok; double v = tol_->text().toDouble(&ok); if (ok && v >= 0) drill_mask_tol = v; refresh(); });
    int x0 = exp_ ? 15 : 12, x1 = exp_ ? 78 : 75;
    subs_ = btn(x0, 153, 60, 14, "Subprograms...", false); last_ = btn(x1, 153, 60, 14, "Last", false);
    connect(subs_, &QAbstractButton::clicked, this, [this] { drill_subs_begin(); emit changed(); });   /* 332: OnSubprogramsPb @18008d010 (core_ui drill_subs_begin) */
    connect(last_, &QAbstractButton::clicked, this, [this] { drill_last(); emit changed(); });   /* 334: OnLastPb (core_ui drill_last) */
    sort_ = btn(x0, 170, 60, 14, "Sorting...", false); edit_ = btn(x1, 170, 60, 14, "Edit...", false);
    connect(edit_, &QAbstractButton::clicked, this, [this] { drill_edit_begin(); emit changed(); });   /* 25157: OnEditPb @18008c410 (core_ui drill_edit_begin) */
    connect(sort_, &QAbstractButton::clicked, this, [this] { drill_sort_open(); emit changed(); });   /* 336: FUN_180073610 case 0xd */
    un_ = btn(x0, 187, 60, 14, "Unselect", false); unall_ = btn(x1, 187, 60, 14, "Unselect all", false);
    if (exp_) {
        group(14, 206, 121, 194);
        radio(19, 215, 48, 10, "Pattern", true); radio(73, 215, 52, 10, "Create points", false);
        radio(19, 233, 48, 10, "Grid", true); radio(72, 233, 61, 10, "Bolt Circle", false);
        { auto *pp = btn(91, 255, 20, 18, "", false); bmp(pp); }   /* 344 Pattern position (tip 0xa7c) */
        { const QString nm = "#file:mcmillres_BMP_283.png"; auto *l = new QLabel(b); l->setGeometry(R(38, 253, 22, 21)); if (Icons::hasImage(nm)) l->setPixmap(Icons::icon(nm, l->width(), l->height()).pixmap(l->size())); else l->setPixmap(genTarget(l->width(), l->height())); l->setEnabled(false); }   /* 3010 (no pack: genTarget) */
        stat(63, 281, 12, 8, "#"); stat(84, 280, 38, 8, "Distance");
        stat(42, 296, 12, 8, "X"); edit(58, 293, 20, 14); edit(82, 293, 40, 14);
        stat(42, 314, 12, 8, "Y"); edit(58, 311, 20, 14); edit(82, 311, 40, 14);
        stat(18, 332, 60, 8, "Radius:"); edit(82, 329, 40, 14); stat(18, 350, 60, 8, "Start angle:"); edit(82, 346, 40, 14);
        stat(18, 367, 60, 8, "Angle between:"); edit(82, 363, 40, 14); stat(18, 384, 60, 8, "# of holes:"); edit(82, 381, 40, 14);
    }
    ok_ = btn(exp_ ? 65 : 62, exp_ ? 409 : 211, 36, 18, "OK", false); btn(exp_ ? 105 : 101, exp_ ? 409 : 211, 36, 18, "Help", false);
    connect(un_, &QAbstractButton::clicked, this, [this] { drill_unselect(); emit changed(); });
    connect(unall_, &QAbstractButton::clicked, this, [this] { drill_unselect_all(); emit changed(); });
    connect(ok_, &QAbstractButton::clicked, this, [this] { emit ok(); });
    for (QObject *o : b->children()) if (auto *w = qobject_cast<QWidget *>(o)) w->show();
    dlg_font(this);
    refresh();
}
PointDialog::PointDialog(QWidget *parent) : FloatDlg("Point Toolpath", parent) {
    QWidget *p = body();
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    auto grp = [&](const char *t, QRect r) { auto *g = new QGroupBox(t, p); g->setGeometry(r); };
    auto btn = [&](const char *t, QRect r) { auto *b = new QPushButton(t, p); b->setGeometry(r); return b; };
    grp("Create Point", R(15, 16, 178, 90)); grp("Edit Point", R(15, 111, 178, 45));
    auto *l = new QLabel("Move type:", p); l->setGeometry(R(21, 30, 55, 8));
    auto *r0 = new QRadioButton("Rapid (G0)", p), *r1 = new QRadioButton("Feed rate (G1)", p);
    r0->setGeometry(R(83, 30, 100, 10)); r1->setGeometry(R(83, 42, 100, 10)); rap_ = r0; feed_ = r1;                /* 4363 / 4362 */
    back_ = btn("<", R(21, 77, 24, 24)); back_->setToolTip("Backup");                                                /* 4297 */
    int x = 21; const char *e[] = { "Edit move type", "Add", "Move", "Remove" };
    for (const char *t : e) { auto *b = btn("", R(x, 124, 24, 24)); b->setEnabled(false); b->setToolTip(QString("%1: NOT PORTED").arg(t)); x += 28; }   /* 4298..4301: run_tp_pt_bar's edit mode */
    ok_ = btn("OK", R(77, 165, 36, 18)); auto *c = btn("Cancel", R(117, 165, 36, 18)), *h = btn("Help", R(157, 165, 36, 18)); h->setEnabled(false);
    ok_->setObjectName("ok"); c->setObjectName("cancel");
    setBodySize(R(0, 0, 203, 195).size()); setClosable(true);
    connect(r0, &QRadioButton::toggled, this, [](bool on) { if (on) point_mode = 0; });
    connect(r1, &QRadioButton::toggled, this, [](bool on) { if (on) point_mode = 1; });
    connect(back_, &QAbstractButton::clicked, this, [this] { point_backup(); refresh(); emit changed(); });
    connect(ok_, &QAbstractButton::clicked, this, [this] { emit ok(); });
    connect(c, &QAbstractButton::clicked, this, [this] { emit closeClicked(); });
}
void PointDialog::refresh() { (point_mode ? feed_ : rap_)->setChecked(true); back_->setEnabled(ncholes > 0); ok_->setEnabled(ncholes > 0); }
void DrillDialog::refresh() { if ((drill_dlg_exp != 0) != exp_) { rebuild(); return; }
    un_->setEnabled(ncholes > 0); unall_->setEnabled(ncholes > 0); ok_->setEnabled(ncholes > 0);
    if (dia_) dia_->setText(QString::number(drill_mask_dia, 'g', 6)); if (tol_ && !tol_->hasFocus()) tol_->setText(QString::number(drill_mask_tol, 'g', 6));
    mask_->setEnabled(!drill_mask_phase && !drill_ent_phase);
    { bool idle = !drill_mask_phase && !drill_ent_phase && !drill_start_phase && !show_drill_sort && !dpm_single; ents_->setEnabled(idle); win_->setEnabled(idle); }
    if (drill_start_phase) { un_->setEnabled(false); unall_->setEnabled(false); ok_->setEnabled(false); mask_->setEnabled(false); }   /* the sort waits for its start point */
    if (dpm_single) mask_->setEnabled(false);            /* Reselect 1 (SetControlsState l.94770): Mask on Arc and Sorting grey */
    last_->setEnabled(!drill_start_phase && !drill_mask_phase && !show_drill_sort && !dpm_single);   /* 334: grey only with DAT_1804f17ed (SetControlsState) */
    sort_->setEnabled(!show_drill_sort && !drill_start_phase && !dpm_single);
    {   bool busy = drill_mask_phase || drill_ent_phase || drill_auto_phase || drill_edit_phase || drill_start_phase || show_drill_sort || dcp.up || dsub.up;
        auto_->setEnabled(!busy && !dpm_single);           /* SetControlsState (l.94770): Reselect 1 greys 2955 */
        edit_->setEnabled(!busy && !dpm_single);           /* 25157: greyed only by Reselect 1 */
        subs_->setEnabled(!busy && drill_subs_enabled());  /* 332: FUN_180073610 case 0xf */
        if (drill_auto_phase || drill_edit_phase) { un_->setEnabled(false); unall_->setEnabled(false); ok_->setEnabled(false); } } }   /* Sorting... 336: SetControlsState greys it only with DAT_1804f17ed (l.94770-94790), every point op (cui_chain.c pt_sort_rec) */

/* ------------------------------------------------------------------------------------------------ Sorting (point_sort_dialog) */
/* mcmill point_sort_dialog @1801f7890: the CPtSortTab sheet FUN_1801f6a40 (caption 2275 "Sorting", pages 2D sort 258 / Rotary sort 348 /
   Cross sort 393 - the third only without product bit 0x10) with OK / Cancel / Help (Apply hidden, FUN_1801f7280). The pages from their
   templates (204 x 257, 183 x 228, 183 x 234): group 1513 "Sort Method" of bitmap check buttons - 2D 1515..1531 (images mcmillres 0x96f..,
   FUN_1801f3e90; BTN18 1532 is hidden: ShowWindow(0) in FUN_1801f47a0), Rotary 1594..1605 (FUN_1801f5dc0), Cross 1607..1622 (FUN_1801f4ec0),
   transparent 0xc0c0c0, tooltips = the method names 2226 + method; the start picture (bitmap 0x112) + "= Start point" 1606; Draw path and
   Filter out duplicates (the same two on every page); 2D: Depth filtering 574 + combo 572 (2276 Off / 2277 / 2278); Rotary: "Sort start
   angle" 1632 / 1633 / 1634 + edit 1635, live only with "Angle"; Cross: "Rotate about" 1628..1630. A click = core_ui drill_sort_btn, a page
   change takes the method and the checks along (FUN_1801f74e0). Help is greyed. The pictures: the pack's keyed bitmaps; no pack, ours (genSortPic). */
DrillSortDialog::DrillSortDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Sorting");
    dlg_font(this);
    auto D = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    const int ox = 7, oy = 22;                           /* the page inside the sheet's tab control (ours) */
    setFixedSize(D(0, 0, 240 + 2 * ox, 257 + oy + 38).size());
    static const char *const TAB[3] = { "2D sort", "Rotary sort", "Cross sort" };
    struct B { int id, x, y, img; };
    static const B B2[17] = { { 1515, 10, 15, 0x985 }, { 1516, 51, 15, 0x972 }, { 1517, 92, 15, 0x976 }, { 1518, 133, 15, 0x97a }, { 1519, 10, 51, 0x96f }, { 1520, 51, 51, 0x973 },
        { 1521, 92, 51, 0x978 }, { 1522, 133, 51, 0x97c }, { 1523, 10, 88, 0x970 }, { 1524, 51, 88, 0x974 }, { 1525, 92, 88, 0x977 }, { 1526, 133, 88, 0x97b },
        { 1527, 10, 125, 0x971 }, { 1528, 51, 125, 0x975 }, { 1529, 92, 125, 0x979 }, { 1530, 133, 125, 0x97d }, { 1531, 10, 162, 0x97e } };
    static const B BR[12] = { { 1594, 10, 15, 0x164 }, { 1595, 10, 51, 0x17c }, { 1596, 10, 88, 0x183 }, { 1597, 51, 15, 0x174 }, { 1598, 51, 51, 0x17e }, { 1599, 51, 88, 0x162 },
        { 1600, 92, 15, 0x176 }, { 1601, 91, 51, 0x180 }, { 1602, 92, 88, 0x166 }, { 1603, 133, 15, 0x179 }, { 1604, 133, 51, 0x181 }, { 1605, 133, 88, 0x168 } };
    static const B BC[16] = { { 1607, 10, 15, 0x1ac }, { 1608, 92, 15, 0x19d }, { 1609, 133, 15, 0x19f }, { 1610, 10, 51, 0x1a1 }, { 1611, 51, 51, 0x1a3 }, { 1612, 133, 125, 0x199 },
        { 1613, 133, 88, 0x191 }, { 1614, 92, 125, 0x197 }, { 1615, 51, 125, 0x195 }, { 1616, 10, 125, 0x193 }, { 1617, 51, 88, 0x18d }, { 1618, 51, 15, 0x19b },
        { 1619, 92, 51, 0x1a6 }, { 1620, 133, 51, 0x1a9 }, { 1621, 10, 88, 0x18c }, { 1622, 92, 88, 0x18f } };
    static const struct { const B *b; int n, gh, sx, sy, px, py, dy, uy; } PG[3] = { { B2, 17, 196, 110, 205, 89, 204, 227, 240 }, { BR, 12, 184, 104, 193, 89, 193, 203, 213 }, { BC, 16, 190, 104, 199, 89, 201, 209, 219 } };
    for (int k = 0; k < 3; k++) {
        auto *t = new QPushButton(TAB[k], this); t->setGeometry(D(ox + 2 + 50 * k, 6, 48, 14)); t->setCheckable(true); tab_.append(t);
        connect(t, &QPushButton::clicked, this, [this, k] { take(); drill_sort_page(k); refresh(); });
        auto *pg = new QWidget(this); pg->setGeometry(D(ox, oy, 240, 257)); page_.append(pg);
        auto *g = new QGroupBox("Sort Method", pg); g->setGeometry(D(5, 5, 170, PG[k].gh));
        for (int i = 0; i < PG[k].n; i++) {
            const B &d = PG[k].b[i]; int id = d.id, m = k == 0 ? drill_sort_button_method(id - 1515) : k == 1 ? drill_sort_rot_method(id) : drill_sort_cross_method(id);
            auto *b = new QPushButton(pg); b->setGeometry(D(d.x, d.y, 37, 34)); b->setCheckable(true); b->setProperty("method", m);
            const char *nm = drill_sort_name(m);
            QPixmap px = keyedPack(d.img);   /* the pack's bitmap d.img (keyed); none: ours, the method run on sample points (genSortPic) */
            if (px.isNull()) px = genSortPic(m, D(0, 0, 37, 34).width() - 6, D(0, 0, 37, 34).height() - 6);
            b->setIcon(QIcon(px)); b->setIconSize(px.size());
            b->setToolTip(nm);
            connect(b, &QPushButton::clicked, this, [this, id] { take(); drill_sort_btn(id); refresh(); });
            btn_.append(b);
        }
        auto *st = new QLabel("= Start point", pg); st->setGeometry(D(PG[k].sx, PG[k].sy, 60, 9));
        { auto *pc = new QLabel(pg); pc->setGeometry(D(PG[k].px, PG[k].py, 13, 11)); QPixmap sp = keyedPack(274);   /* the start picture (bitmap 0x112); no pack: a red plus */
          if (sp.isNull()) { sp = QPixmap(pc->size()); sp.fill(Qt::transparent); QPainter g(&sp); genPlus(g, QPointF(sp.width() / 2.0, sp.height() / 2.0), std::min(sp.width(), sp.height()) / 2.0 - 2, QColor(220, 30, 30)); }
          pc->setPixmap(sp); }
        path_[k] = new QCheckBox("Draw path", pg); path_[k]->setGeometry(D(9, PG[k].dy, 90, 10));
        dup_[k] = new QCheckBox("Filter out duplicates", pg); dup_[k]->setGeometry(D(9, PG[k].uy, 100, 10));
        connect(path_[k], &QCheckBox::toggled, this, [this](bool on) { if (!filling_) dsd_path = on; });
        connect(dup_[k], &QCheckBox::toggled, this, [this](bool on) { if (!filling_) dsd_dup = on; });
    }
    auto *dl = new QLabel("Depth filtering", page_[0]); dl->setGeometry(D(112, 226, 80, 9));
    depth_ = new QComboBox(page_[0]); depth_->setGeometry(D(112, 238, 125, 14)); depth_->addItems({ "Off", "Use entity at lowest Z depth", "Use entity at highest Z depth" });
    connect(depth_, QOverload<int>::of(&QComboBox::activated), this, [](int v) { dsd_depth = v; });
    auto *ga = new QGroupBox("Sort start angle", page_[1]); ga->setGeometry(D(24, 138, 135, 45)); ga->lower();
    static const char *const AN[3] = { "0 degrees", "180 degrees", "Angle" }, *const AX[3] = { "X axis", "Y axis", "Z axis" };
    for (int k = 0; k < 3; k++) { ang_[k] = new QRadioButton(AN[k], page_[1]); ang_[k]->setGeometry(D(35, 148 + 10 * k, 57, 10)); ang_[k]->setAutoExclusive(false);
        connect(ang_[k], &QRadioButton::clicked, this, [this, k] { take(); dsd_ang = k; refresh(); }); }
    deg_ = new QLineEdit(page_[1]); deg_->setGeometry(D(94, 168, 40, 12));
    auto *gx = new QGroupBox("Rotate about", page_[2]); gx->setGeometry(D(24, 164, 135, 25)); gx->lower();
    for (int k = 0; k < 3; k++) { axis_[k] = new QRadioButton(AX[k], page_[2]); axis_[k]->setGeometry(D(29 + 45 * k, 174, 38, 10)); axis_[k]->setAutoExclusive(false);
        connect(axis_[k], &QRadioButton::clicked, this, [this, k] { dsd_axis = k; refresh(); }); }
    int by = 257 + oy + 14;
    auto *ok = new QPushButton("OK", this); ok->setGeometry(D(60, by, 46, 16));
    auto *ca = new QPushButton("Cancel", this); ca->setGeometry(D(110, by, 46, 16));
    auto *he = new QPushButton("Help", this); he->setGeometry(D(160, by, 46, 16)); he->setEnabled(false);
    connect(ok, &QPushButton::clicked, this, [this] { take(); drill_sort_ok(1); accept(); });
    connect(ca, &QPushButton::clicked, this, [this] { drill_sort_ok(0); reject(); });
    refresh();
}
void DrillSortDialog::take() {                           /* DDX of the Rotary page's angle */
    bool k; double v = deg_->text().toDouble(&k); if (dsd_ang == 2 && k && deg_->isModified()) dsd_deg = v;
}
void DrillSortDialog::refresh() {
    filling_ = true;
    for (int k = 0; k < 3; k++) {
        tab_[k]->setChecked(k == dsd_page); page_[k]->setVisible(k == dsd_page);
        path_[k]->setChecked(dsd_path); dup_[k]->setChecked(dsd_dup);
        ang_[k]->setChecked(dsd_ang == k); axis_[k]->setChecked(dsd_axis == k);
    }
    for (auto *b : btn_) b->setChecked(dsd_method > 0 && b->property("method").toInt() == dsd_method);
    depth_->setCurrentIndex(dsd_depth);
    deg_->setText(QString::number(dsd_deg, 'g', 10)); deg_->setEnabled(dsd_ang == 2);
    filling_ = false;
}
void DrillSortDialog::dump() const {
    printf("    sortdlg \"%s\" page %d\n", windowTitle().toUtf8().constData(), dsd_page);
    for (auto *b : btn_) if (b->isVisibleTo(this)) printf("    sortdlg button %d %s%s\n", b->property("method").toInt(), b->toolTip().toUtf8().constData(), b->isChecked() ? " *" : "");
    printf("    sortdlg path %d dup %d", path_[dsd_page]->isChecked(), dup_[dsd_page]->isChecked());
    if (dsd_page == 0) printf(" depth '%s'", depth_->currentText().toUtf8().constData());
    if (dsd_page == 1) printf(" angle radios %d%d%d edit '%s'%s", ang_[0]->isChecked(), ang_[1]->isChecked(), ang_[2]->isChecked(), deg_->text().toUtf8().constData(), deg_->isEnabled() ? "" : " grey");
    if (dsd_page == 2) printf(" axis radios %d%d%d", axis_[0]->isChecked(), axis_[1]->isChecked(), axis_[2]->isChecked());
    printf("\n");
}

/* ------------------------------------------------------------------------------------------------ Chaining Options (405) */
/* mccoreres dialog 405 (143 x 403 dialog units), mccore CChainOptions (decomp/mccore_chain_feat_opts.c;
   set_chain_options 0x1801fab10 -> FUN_1801fa9a0: ctor FUN_1801f8a60, init FUN_1801f9a20, DDX FUN_1801f8ef0, OK
   FUN_1801f9680, message map @0x180d2a110), laid out from its template. Session only - the config file is not written.
   Controls (DDX): Mask - 2469 Entity check (chain_use_ent_mask, 6025), 1893 Color (chain_color_filter), 2461 Level
   (chain_level_filter), 2471 / 2473 Closed / Open chains (6013 / 6012), 547 Section angle check (chain_section_stop_angle_on
   6017) + edit 407 (MCReal 0..180 degrees, 6011; enabled by 547, FUN_1801f9870); 2466 Ignore depths (chain_ignore_depths
   6003), 2468 Start chain at point (6009) and 2520 Break closest entity to thread point (6010) exclude each other
   (FUN_1801f98f0 / FUN_1801f9230), 2475 Allow surface edges in Single mode (6026; with it Single mode picks surfaces:
   formats/chaining.md "Surfaces in the Chaining dialog"), 702 Break entities in Dynamic (6007);
   Closed chains: radio 2496 CW / 2501 CCW (chain_direction, 6001) + check 2493 Use cursor position (6002); Open chains:
   radio 2508 One way / 2510 Zigzag (6000); Nested chains: combo 2901 Sorting (mccoreres 5132-5136, nested_chain_sort_mode
   6006), 2512 Infinite nesting (6004), 2536 Reverse inner chains (6005); combo 2447 Sync mode (mccoreres 4200-4206,
   g_chain_sync_mode 6008, > 6 -> 0); edits 2350 Chaining tolerance (MCReal tol .. 1e38, chain_tol) and 2359 Plane
   tolerance (MCReal tol .. 1e38, chain_plane_tol 1002). The Entity / Color / Level buttons (596 / 25114 / 25261, enabled
   by their checks, FUN_1801f9940) open CEntMaskDlg (dialog 6466, FUN_1801f8b80) and the colour / level mask dialogs
   (FUN_18064d9d0 / FUN_18065b670): ported 2026-11-30 (ChainMaskDialog below; the masks' effects: formats/chaining.md "Entity /
   colour / level masks"). Kept without an effect here: Section angle (surface
   edges only), Break closest entity (lathe thread points). Break entities in Dynamic (FUN_1801e25e0 / 28e0 / 2be0, prompt 4230)
   and the Sync mode (chain_it_sync: Surfaces > Ruled/Lofted) work since 2026-11-30 (core_ui cui_chain.c dyn_break / chain_sync_step;
   formats/chaining.md "Break entities in Dynamic", "Sync modes"). Help greyed.
   The model: core_ui chain_opts_init / chain_opts_exclusive / chain_opts_ok (cui_chain.c); mcamui chain_opts_draw. */
ChainOptsDialog::ChainOptsDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Chaining Options");
    dlg_font(this);
    chain_opts_init(&o_);                                /* FUN_1801f9a20 */
    setFixedSize(chainDu(this, 0, 0, 143, 403).size());
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    auto group = [&](int x, int y, int w, int h, const char *t) { auto *g = new QGroupBox(t, this); g->setGeometry(R(x, y, w, h)); };
    auto check = [&](int x, int y, int w, int h, const char *t, int *v) {
        auto *c = new QCheckBox(t, this); c->setGeometry(R(x, y, w, h)); c->setChecked(*v != 0); checks_.push_back({ c, v }); return c; };
    auto grey = [&](int x, int y, int w, int h, const char *t) { auto *p = new QPushButton(t, this); p->setGeometry(R(x, y, w, h)); p->setEnabled(false); };
    auto stat = [&](int x, int y, int w, int h, const char *t) { auto *l = new QLabel(t, this); l->setGeometry(R(x, y, w, h)); };
    auto real = [&](int x, int y, int w, int h, double v) { auto *e = new QLineEdit(QString::asprintf("%g", v), this); e->setGeometry(R(x, y, w, h)); return e; };
    group(7, 6, 130, 125, "Mask");
    /* 2026-11-30 (branch chain-masks): the buttons open the mask dialogs (ChainMaskDialog, core_ui cui_chainmask.c); each is enabled by its
       check (FUN_1801f9940 on OnShowWindow FUN_1801f98c0 and on every check's BN_CLICKED -> FUN_1801f9100 = UpdateData + FUN_1801f9940:
       message map 0x180d2a110, read from mccore.dll) */
    auto btn = [&](int x, int y, int w, int h, const char *t) { auto *p = new QPushButton(t, this); p->setGeometry(R(x, y, w, h)); return p; };
    entC_ = check(12, 23, 10, 10, "", &o_.ent); entB_ = btn(29, 17, 52, 18, "Entity");
    colC_ = check(12, 45, 10, 10, "", &o_.col); colB_ = btn(29, 40, 52, 18, "Color");
    levC_ = check(12, 67, 10, 10, "", &o_.lev); levB_ = btn(29, 63, 52, 18, "Level");
    for (QCheckBox *c : { entC_, colC_, levC_ }) connect(c, &QCheckBox::clicked, this, [this] { enables(); });
    connect(entB_, &QPushButton::clicked, this, [this] { openMask(CMASK_ENT); });
    connect(colB_, &QPushButton::clicked, this, [this] { openMask(CMASK_COL); });
    connect(levB_, &QPushButton::clicked, this, [this] { openMask(CMASK_LEV); });
    enables();
    check(12, 86, 87, 10, "Closed chains", &o_.closed); check(12, 99, 87, 10, "Open chains", &o_.open);
    QCheckBox *sect = check(12, 112, 77, 10, "Section angle", &o_.sect); ang_ = real(91, 110, 40, 14, o_.ang); ang_->setEnabled(o_.sect != 0);
    connect(sect, &QCheckBox::toggled, ang_, &QWidget::setEnabled);   /* FUN_1801f9870: 407 enabled by 547 */
    check(7, 135, 124, 10, "Ignore depths (in 3D mode)", &o_.ign);
    QCheckBox *spt = check(7, 147, 124, 10, "Start chain at point", &o_.spt);
    check(7, 159, 124, 10, "Allow surface edges in Single mode", &o_.surf); check(7, 171, 124, 10, "Break entities in Dynamic", &o_.dbrk);
    QCheckBox *brk = check(7, 183, 124, 10, "Break closest entity to thread point", &o_.brk);
    connect(spt, &QCheckBox::clicked, this, [spt, brk](bool on) { if (on) brk->setChecked(false); (void)spt; });   /* FUN_1801f98f0 (chain_opts_exclusive 0) */
    connect(brk, &QCheckBox::clicked, this, [spt, brk](bool on) { if (on) spt->setChecked(false); (void)brk; });   /* FUN_1801f9230 (chain_opts_exclusive 1) */
    group(7, 196, 130, 36, "Closed chains");
    cw_ = new QRadioButton("CW", this); cw_->setGeometry(R(13, 207, 60, 10)); ccw_ = new QRadioButton("CCW", this); ccw_->setGeometry(R(77, 206, 54, 10));
    { auto *g = new QButtonGroup(this); g->addButton(cw_); g->addButton(ccw_); (o_.ccw ? ccw_ : cw_)->setChecked(true); }
    check(13, 220, 118, 10, "Use cursor position", &o_.cur);
    group(7, 236, 130, 27, "Open chains");
    oneway_ = new QRadioButton("One way", this); oneway_->setGeometry(R(13, 248, 60, 10)); zig_ = new QRadioButton("Zigzag", this); zig_->setGeometry(R(77, 248, 54, 10));
    { auto *g = new QButtonGroup(this); g->addButton(oneway_); g->addButton(zig_); (o_.zig ? zig_ : oneway_)->setChecked(true); }
    group(7, 265, 130, 52, "Nested chains");
    stat(13, 278, 39, 10, "Sorting");
    sort_ = new QComboBox(this); sort_->setGeometry(R(55, 276, 75, 12)); for (auto *t : CHO_SORT) sort_->addItem(t); sort_->setCurrentIndex(o_.sort);
    check(13, 292, 118, 10, "Infinite nesting in area chains", &o_.inf); check(13, 303, 118, 10, "Reverse inner chains", &o_.rinv);
    stat(7, 324, 56, 11, "Sync mode");
    sync_ = new QComboBox(this); sync_->setGeometry(R(61, 322, 72, 12)); for (auto *t : CHO_SYNC) sync_->addItem(t); sync_->setCurrentIndex(o_.sync);
    stat(7, 343, 84, 8, "Chaining tolerance:"); tol_ = real(93, 340, 40, 14, o_.tol);
    stat(7, 362, 82, 8, "Plane tolerance:"); ptol_ = real(93, 358, 40, 14, o_.ptol);
    auto *ok = new QPushButton("OK", this); ok->setGeometry(R(18, 379, 36, 18)); ok->setDefault(true);
    auto *cancel = new QPushButton("Cancel", this); cancel->setGeometry(R(58, 379, 36, 18));
    grey(98, 379, 36, 18, "Help");
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    dlg_font(this);
}
/* MCReal edit: the value is taken when it parses and lies in [lo, hi] (mcamui REAL) */
static void real_take(QLineEdit *e, double *v, double lo, double hi) {
    QByteArray b = e->text().toUtf8(); char *end; double t = strtod(b.constData(), &end);
    if (end != b.constData() && t >= lo && t <= hi) *v = t;
}
void ChainOptsDialog::accept() {                         /* FUN_1801f9680 (core_ui chain_opts_ok) */
    for (auto &c : checks_) *c.second = c.first->isChecked();
    o_.ccw = ccw_->isChecked(); o_.zig = zig_->isChecked(); o_.sort = sort_->currentIndex(); o_.sync = sync_->currentIndex();
    if (o_.sect) real_take(ang_, &o_.ang, 0.0, 180.0);
    real_take(tol_, &o_.tol, cfg_sys_tol, 1e38); real_take(ptol_, &o_.ptol, cfg_sys_tol, 1e38);
    chain_opts_ok(&o_);
    QDialog::accept();
}
void ChainOptsDialog::reject() { show_chain_opts = 0; QDialog::reject(); }
void ChainOptsDialog::dump() const {
    printf("    chaining options:");
    for (auto &c : checks_) printf(" %s=%d", c.first->text().isEmpty() ? "mask" : c.first->text().toUtf8().constData(), c.first->isChecked());
    printf(" ccw=%d zig=%d sort=%d sync=%d tol=%s ptol=%s ang=%s\n", ccw_->isChecked(), zig_->isChecked(), sort_->currentIndex(), sync_->currentIndex(),
           tol_->text().toUtf8().constData(), ptol_->text().toUtf8().constData(), ang_->text().toUtf8().constData());
    printf("    chain opts mask: buttons %d %d %d types %#x col_on %d lev_on %d inv %d cols", entB_->isEnabled(), colB_->isEnabled(), levB_->isEnabled(),
           o_.mask.types, o_.mask.col_on, o_.mask.lev_on, o_.mask.inv);
    for (int c = 0; c < 256; c++) if (o_.mask.col[c]) printf(" %d", c);
    printf(" levs"); for (int i = 0; i < o_.mask.nlev; i++) printf(" %d", o_.mask.lev[i]);
    printf("\n");
    if (mask_) mask_->dump();
}
void ChainOptsDialog::enables() {                        /* FUN_1801f9940: 596 / 25114 / 25261 enabled by 2469 / 1893 / 2461 */
    entB_->setEnabled(entC_->isChecked()); colB_->setEnabled(colC_->isChecked()); levB_->setEnabled(levC_->isChecked());
}
void ChainOptsDialog::openMask(int kind) {
    if (mask_) return;
    for (auto &c : checks_) *c.second = c.first->isChecked();   /* (the checks as UpdateData(1) would have them) */
    mask_ = new ChainMaskDialog(this, kind, &o_); mask_->setAttribute(Qt::WA_DeleteOnClose);
    connect(mask_, &QObject::destroyed, this, [this] { mask_ = nullptr; });
    place_mc_dialog(mask_);                              /* CEntMaskDlg / CSelMaskColorDlg / CSelMaskLevelDlg OnInitDialog FUN_1801f9500 / FUN_18064df00 /
                                                            FUN_18065baa0 -> MCDialog::OnInitDialog's place (UI-1b) */
    mask_->open();                                       /* DoModal over the options */
}
/* the mask dialog's DoModal returned: IDOK -> its result is already in o_.mask (cmask_ok), then UpdateData(0) (Ordinal_13906(this, 0)) */
void ChainOptsDialog::maskDone(bool ok) { (void)ok; enables(); }
/* tests: codlgset:ID=V - 2469 / 1893 / 2461 the mask checks (0 / 1), 596 / 25114 / 25261 the buttons, 1 OK, 2 Cancel */
bool ChainOptsDialog::testSet(const QString &key, const QString &v) {
    int id = key.toInt(); bool on = v.toInt() != 0;
    auto clickCheck = [&](QCheckBox *b) { if (b->isChecked() != on) b->click(); return true; };
    auto clickBtn = [&](QPushButton *b) { if (!b->isEnabled()) return false; b->click(); return true; };
    switch (id) {
    case 2469: return clickCheck(entC_); case 1893: return clickCheck(colC_); case 2461: return clickCheck(levC_);
    case 596: return clickBtn(entB_); case 25114: return clickBtn(colB_); case 25261: return clickBtn(levB_);
    case 1: accept(); return true;
    case 2: reject(); return true;
    }
    return false;
}

/* ------------------------------------------------------------------------------------------------ Entity / Color / Level Mask (6466 / 1066 / 6459) */
/* mccoreres dialogs 6466 "Entity Mask" (136 x 303 du), 1066 "Color Mask" (136 x 327), 6459 "Level Mask" (176 x 362), laid out from their
   templates (exports/mccoreres_dialogs.tsv); the model is core_ui cui_chainmask.c (formats/chaining.md "Entity / colour / level masks").
   The list is a CBitmapListBox (owner-drawn, FUN_180659110): the check image mccoreres bitmap 3200 (checked) / 3201 (not) - CreateMappedBitmap
   silver -> green when the item is present (+0x100), red -> grey when not (FUN_180657f10; neither colour occurs in the pack's images, so they
   are drawn as they are) - then the item's own bitmap (CColorListBox FUN_18065b1e0: bitmap 218 with silver -> the colour, Wd_colors; the
   entity / level lists have none, FUN_18065b2f0 / FUN_18065b300 return 0), then the text in COLOR_BTNTEXT when present, else 0xc0c0c0.
   Clicks: LBN_SELCHANGE FUN_180659600 (core_ui cmask_click). The templates have no Cancel: Esc / the close box end DoModal with IDCANCEL.
   Help (9) greyed. */
ChainMaskDialog *ChainMaskDialog::picking;
ChainMaskDialog::ChainMaskDialog(ChainOptsDialog *parent, int kind, ChainOpts *opts) : QDialog(parent), opts_(parent), o_(opts) {
    cmask_open(&d_, kind, opts);
    dlg_font(this);
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    auto btn = [&](int x, int y, int w, int h, const char *t) { auto *p = new QPushButton(t, this); p->setGeometry(R(x, y, w, h)); return p; };
    auto group = [&](int x, int y, int w, int h, const char *t) { auto *g = new QGroupBox(t, this); g->setGeometry(R(x, y, w, h)); };
    list_ = new QListWidget(this); list_->setSelectionMode(QAbstractItemView::NoSelection); list_->setIconSize(QSize(16, 16));
    QPushButton *all, *clr, *ok, *help, *same = nullptr;
    if (kind == CMASK_ENT) {
        setWindowTitle("Entity Mask"); setFixedSize(R(0, 0, 136, 303).size());
        group(7, 7, 118, 269, "Entity"); list_->setGeometry(R(17, 20, 99, 226));
        all = btn(15, 255, 50, 14, "Select All"); clr = btn(67, 255, 50, 14, "Clear All");   /* 4172 / 4173 */
        ok = btn(53, 278, 36, 18, "OK"); help = btn(93, 278, 36, 18, "Help");
    } else if (kind == CMASK_COL) {
        setWindowTitle("Color Mask"); setFixedSize(R(0, 0, 136, 327).size());
        same = btn(75, 5, 50, 14, "Same as ...");                                             /* 739 */
        group(8, 25, 118, 269, "Color"); list_->setGeometry(R(17, 39, 99, 230)); list_->setIconSize(QSize(16 + 96 + 2, 16));
        all = btn(15, 273, 50, 14, "Select All"); clr = btn(68, 273, 50, 14, "Clear All");    /* 745 / 749 */
        ok = btn(53, 302, 36, 18, "OK"); help = btn(93, 302, 36, 18, "Help");
    } else {
        setWindowTitle("Level Mask"); setFixedSize(R(0, 0, 176, 362).size());
        same = btn(117, 6, 50, 14, "Same as ...");                                            /* 737 */
        group(8, 25, 160, 307, "Level"); list_->setGeometry(R(17, 39, 141, 266));
        all = btn(23, 308, 50, 14, "Select All"); clr = btn(99, 308, 50, 14, "Clear All");    /* 730 / 733 */
        inv_ = new QPushButton(this); inv_->setGeometry(R(8, 339, 30, 16));                     /* 742: bitmap 5743 + mask +10 (FUN_18065bce0) */
        ok = btn(92, 337, 36, 18, "OK"); help = btn(133, 337, 36, 18, "Help");
        connect(inv_, &QPushButton::clicked, this, [this] { cmask_invert(&d_); refresh(); });
    }
    list_->raise(); ok->setDefault(true); help->setEnabled(false);
    connect(all, &QPushButton::clicked, this, [this] { cmask_all(&d_, 1); refresh(); });
    connect(clr, &QPushButton::clicked, this, [this] { cmask_all(&d_, 0); refresh(); });
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    if (same) connect(same, &QPushButton::clicked, this, [this] { startPick(); });
    connect(list_, &QListWidget::itemPressed, this, [this](QListWidgetItem *it) {
        Qt::KeyboardModifiers m = QApplication::keyboardModifiers();
        itemClick(list_->row(it), m & Qt::ControlModifier, m & Qt::ShiftModifier); });
    dlg_font(this);
    refresh();
}
ChainMaskDialog::~ChainMaskDialog() { if (picking == this) picking = nullptr; cmask_free(&d_); }
void ChainMaskDialog::refresh() {
    auto img = [](const char *nm) { return Icons::image(QString("#file:mccoreres_BMP_%1.png").arg(nm)).toImage().convertToFormat(QImage::Format_ARGB32); };
    QImage on = img("3200"), off = img("3201"), sw = img("218");
    list_->clear();
    for (int i = 0; i < d_.n; i++) {
        char t[400]; cmask_text(&d_, i, t, sizeof t);
        QImage ck = d_.chk[i] ? on : off;
        QImage pic(ck.isNull() ? 16 : ck.width(), 16, QImage::Format_ARGB32); pic.fill(Qt::white);
        if (d_.kind == CMASK_COL && !sw.isNull()) {          /* the swatch after the check image (FUN_18065b1e0: silver -> Wd_colors[c]) */
            float rgb[3] = { 0, 0, 0 }; mc_rgb((unsigned char)d_.val[i], rgb);
            QImage s = sw.copy(); QRgb from = qRgb(192, 192, 192), to = qRgb((int)(rgb[0] * 255), (int)(rgb[1] * 255), (int)(rgb[2] * 255));
            for (int y = 0; y < s.height(); y++) for (int x = 0; x < s.width(); x++) if ((s.pixel(x, y) & 0xffffff) == (from & 0xffffff)) s.setPixel(x, y, to);
            QImage both(pic.width() + 2 + s.width(), 16, QImage::Format_ARGB32); both.fill(Qt::white);
            QPainter p(&both); if (!ck.isNull()) p.drawImage(0, 0, ck); p.drawImage(pic.width() + 2, 0, s); p.end(); pic = both;
        } else if (!ck.isNull()) { QPainter p(&pic); p.drawImage(0, 0, ck); }
        auto *it = new QListWidgetItem(QIcon(QPixmap::fromImage(pic)), QString::fromUtf8(t).replace('\t', "    "), list_);
        it->setForeground(d_.en[i] ? palette().color(QPalette::ButtonText) : QColor(0xc0, 0xc0, 0xc0));
    }
    if (inv_) { QString nm = QString("#file:mccoreres_BMP_%1.png").arg(5743 + (d_.m.inv ? 1 : 0));
        if (Icons::hasImage(nm)) { inv_->setIcon(Icons::icon(nm, 39, 20)); inv_->setIconSize(QSize(39, 20)); inv_->setText(QString()); }
        else inv_->setText(d_.m.inv ? "-" : "+"); }
}
void ChainMaskDialog::itemClick(int row, bool ctrl, bool shift) { cmask_click(&d_, row, ctrl, shift); refresh(); }
void ChainMaskDialog::startPick() {                       /* FUN_18064dfb0 / FUN_18065bb80: AfxSuspendWindow, select_ent, AfxResumeWindow */
    picking = this; hide(); opts_->hide();
    snprintf(cam_msg, sizeof cam_msg, "%s", "");          /* select_ent's prompt: an empty CString (Ordinal_310) */
    if (parentWidget() && parentWidget()->parentWidget()) parentWidget()->parentWidget()->update();
}
void ChainMaskDialog::picked(int e) {
    picking = nullptr;
    if (e >= 0) cmask_same(&d_, e);
    opts_->show(); show(); raise(); refresh();
}
void ChainMaskDialog::accept() { cmask_ok(&d_, o_); cmask_dlg = nullptr; QDialog::accept(); opts_->maskDone(true); }
void ChainMaskDialog::reject() { cmask_dlg = nullptr; QDialog::reject(); opts_->maskDone(false); }
void ChainMaskDialog::dump() const {
    printf("    chain mask %s on %d types %#x inv %d items %d:", d_.kind == CMASK_ENT ? "entity" : d_.kind == CMASK_COL ? "color" : "level", d_.m.on, d_.m.types, d_.m.inv, d_.n);
    for (int i = 0; i < d_.n; i++) { char t[400]; cmask_text(&d_, i, t, sizeof t); for (char *q = t; *q; q++) if (*q == '\t') *q = '|';
        printf(" [%s%s%s]", d_.chk[i] ? "x" : " ", d_.en[i] ? "" : "~", t); }
    printf("\n");
}
/* tests: cmdlgset:item=I[,ctrl|,shift] (a click on row I), 4172 / 745 / 730 Select All, 4173 / 749 / 733 Clear All, 742 the level invert,
   739 / 737 Same as ... (then a view click picks), 1 OK, 2 close (IDCANCEL) */
bool ChainMaskDialog::testSet(const QString &key, const QString &v) {
    if (key == "item") { int r = v.section(',', 0, 0).toInt(); QString m = v.section(',', 1, 1);
        if (r < 0 || r >= d_.n) return false; itemClick(r, m == "ctrl", m == "shift"); return true; }
    int id = key.toInt();
    if (id == 4172 || id == 745 || id == 730) { cmask_all(&d_, 1); refresh(); return true; }
    if (id == 4173 || id == 749 || id == 733) { cmask_all(&d_, 0); refresh(); return true; }
    if (id == 742 && inv_) { inv_->click(); return true; }
    if ((id == 739 && d_.kind == CMASK_COL) || (id == 737 && d_.kind == CMASK_LEV)) { startPick(); return true; }
    if (id == 1) { accept(); return true; }
    if (id == 2) { reject(); return true; }
    return false;
}

/* ------------------------------------------------------------------------------------------------ Chain Feature Options (9436) */
/* mccoreres dialog 9436 "Chain Feature" (201 x 337 du), ChainFeatureDlg (mccore ctor FUN_1801f6590, DoDataExchange FUN_1801f68a0,
   OnInitDialog FUN_1801f7340, message map 0x1812d37e0): the controls at the template positions; every check box / radio and the two
   combos' CBN_SELCHANGE run FUN_1801f6f40 (the style / width combo picked -> its value and switch, then FUN_1801f79c0); Select All
   10105 FUN_1801f7270, Deselect All 10106 FUN_1801f7020, Select Color 10093 FUN_1801f6e40 (sel_color_dialog), Select Level 10104
   FUN_1801f6ec0 (sel_level_dialog), Same as... 10107 / Color / Level / Style / Width Ent 10111-10114 FUN_1801f7530 (select_ent 280),
   Load 10108 FUN_1801f7060 / Save 10109 FUN_1801f7170 (*.Chain, ChainFeatureOptions::Serialize), Apply 12321 = vfunc 0x388
   (FUN_1801f6e00), OK = the same + OnOK; the colour swatch 1281 is owner-drawn in the colour (FUN_1801f72e0). Button bitmaps
   (FUN_1801f6c20): mccoreres 0x61d2 / 0x481 / 0x49b / 0x15a8 / 0x15a7 / 0x496 / 0x495; the template's tooltip text where the
   pack has no image */
ChainFeatDialog *ChainFeatDialog::current;
static QPushButton *bmpButton(QWidget *p, const QRect &r, int bmp, const char *tip) {
    auto *b = new QPushButton(p); b->setGeometry(r); b->setToolTip(tip);
    QString nm = QString("#file:mccoreres_BMP_%1.png").arg(bmp);
    if (Icons::hasImage(nm)) { b->setIcon(Icons::icon(nm, r.width() - 4, r.height() - 4)); b->setIconSize(QSize(r.width() - 4, r.height() - 4)); }
    else b->setText(QString(tip).left(r.width() > 30 ? 6 : 2));
    return b;
}
ChainFeatDialog::ChainFeatDialog(QWidget *parent) : QDialog(parent) {
    current = this;
    setWindowTitle("Chain Feature");
    dlg_font(this);
    cf_opts_dialog_open(&o_);                            /* FUN_1801ec710: DAT_1812d3081 -> the configuration's options, then DAT_1813c4c40 */
    setFixedSize(chainDu(this, 0, 0, 201, 337).size());
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    auto group = [&](int x, int y, int w, int h, const char *t) { auto *g = new QGroupBox(t, this); g->setGeometry(R(x, y, w, h)); };
    auto check = [&](int x, int y, int w, int h, const char *t) { auto *c = new QCheckBox(t, this); c->setGeometry(R(x, y, w, h));
        connect(c, &QCheckBox::clicked, this, [this] { fromCtl(); toCtl(); }); return c; };
    group(16, 17, 170, 123, "Feature Precision");
    ident_ = new QRadioButton("Identical", this); ident_->setGeometry(R(28, 34, 43, 10));
    shape_ = new QRadioButton("Shape Match", this); shape_->setGeometry(R(27, 48, 57, 10));
    { auto *g = new QButtonGroup(this); g->addButton(ident_); g->addButton(shape_); }
    for (auto *rb : { ident_, shape_ }) connect(rb, &QRadioButton::clicked, this, [this] { fromCtl(); toCtl(); });
    perim_ = check(37, 65, 112, 10, "Shape Perimeter filter");
    perimCmb_ = new QComboBox(this); perimCmb_->setGeometry(R(49, 82, 47, 12));
    perimCmb_->addItem("All", 0); perimCmb_->addItem(">=", 1); perimCmb_->addItem("<=", 2);   /* OnInitDialog: 4587 "All", ">=", "<=" */
    scaled_ = check(37, 98, 100, 10, "Scaled Shapes");
    mirror_ = check(31, 116, 147, 10, "Recognize mirrored shapes");
    group(16, 146, 171, 137, " ");
    attr_ = check(20, 146, 125, 10, "Attribute Matching");
    auto *all = bmpButton(this, R(153, 145, 14, 14), 0x496, "Select All");
    auto *none = bmpButton(this, R(169, 145, 14, 14), 0x495, "Deselect All");
    col_ = check(28, 166, 67, 10, "Color");
    colSel_ = bmpButton(this, R(95, 160, 20, 19), 0x61d2, "Select Color");
    colSw_ = new QPushButton(this); colSw_->setGeometry(R(120, 162, 20, 14)); colSw_->setFlat(true);
    colEnt_ = bmpButton(this, R(148, 161, 20, 19), 0x49b, "Color Ent");
    lev_ = check(28, 184, 67, 10, "Level");
    levSel_ = bmpButton(this, R(95, 180, 20, 19), 0x481, "Select Level");
    levEd_ = new QLineEdit(this); levEd_->setGeometry(R(120, 183, 20, 14));
    levEnt_ = bmpButton(this, R(148, 183, 20, 19), 0x49b, "Level Ent");
    sty_ = check(28, 202, 65, 10, "Style");
    styCmb_ = makeAttrCombo(this, 0); styCmb_->setGeometry(R(96, 202, 45, 12));
    styEnt_ = bmpButton(this, R(148, 201, 20, 19), 0x49b, "Style Ent");
    wid_ = check(28, 220, 63, 10, "Width");
    widCmb_ = makeAttrCombo(this, 1); widCmb_->setGeometry(R(96, 220, 45, 14));
    widEnt_ = bmpButton(this, R(148, 222, 20, 19), 0x49b, "Width Ent");
    view_ = check(28, 238, 64, 10, "View");
    auto *same = new QPushButton("Same as...", this); same->setGeometry(R(77, 258, 50, 14));
    auto *save = bmpButton(this, R(62, 291, 36, 18), 0x15a8, "Save");
    auto *load = bmpButton(this, R(100, 291, 36, 18), 0x15a7, "Load");
    auto *ok = new QPushButton("OK", this); ok->setGeometry(R(44, 312, 36, 18)); ok->setDefault(true);
    auto *applyB = new QPushButton("Apply", this); applyB->setGeometry(R(82, 312, 36, 18));
    auto *help = new QPushButton("Help", this); help->setGeometry(R(120, 312, 36, 18)); help->setEnabled(false);   /* the help file: not here */
    for (auto *c : { perimCmb_, styCmb_, widCmb_ }) connect(c, &QComboBox::activated, this, [this] { fromCtl(); toCtl(); });
    connect(levEd_, &QLineEdit::editingFinished, this, [this] { fromCtl(); toCtl(); });
    connect(all, &QPushButton::clicked, this, [this] { fromCtl(); o_.attr = 1; o_.col_on = o_.lev_on = o_.sty_on = o_.wid_on = 1; o_.view_on = 1; toCtl(); });   /* FUN_1801f7270 */
    connect(none, &QPushButton::clicked, this, [this] { fromCtl(); o_.attr = 0; o_.view_on = 0; o_.col_on = o_.lev_on = o_.sty_on = o_.wid_on = 0; toCtl(); });   /* FUN_1801f7020 */
    connect(colSel_, &QPushButton::clicked, this, [this] { fromCtl();   /* FUN_1801f6e40: sel_color_dialog; a new colour turns the switch on */
        color_dialog(o_.col, 1, [](int c) { if (current && c != current->o_.col) { current->o_.col = c; current->o_.col_on = 1; current->toCtl(); } }); });
    connect(levSel_, &QPushButton::clicked, this, [this] { fromCtl();   /* FUN_1801f6ec0: sel_level_dialog */
        level_dialog(o_.lev, [](int lv) { if (current && lv != current->o_.lev) { current->o_.lev = lv; current->o_.lev_on = 1; current->toCtl(); } }); });
    connect(same, &QPushButton::clicked, this, [this] { startPick(0); });
    connect(colEnt_, &QPushButton::clicked, this, [this] { startPick(1); });
    connect(levEnt_, &QPushButton::clicked, this, [this] { startPick(2); });
    connect(styEnt_, &QPushButton::clicked, this, [this] { startPick(3); });
    connect(widEnt_, &QPushButton::clicked, this, [this] { startPick(4); });
    connect(load, &QPushButton::clicked, this, [this] {      /* FUN_1801f7060: CFileDialog(open, "Chain", "*.Chain") */
        QString f = QFileDialog::getOpenFileName(this, "Load", QString(), "Chain Feature Options Files (*.Chain)");
        if (!f.isEmpty()) { fromCtl(); if (cf_opts_load(f.toUtf8().constData(), &o_)) toCtl(); } });
    connect(save, &QPushButton::clicked, this, [this] {      /* FUN_1801f7170: CFileDialog(save, "Chain", "*.Chain") */
        QString f = QFileDialog::getSaveFileName(this, "Save", QString(), "Chain Feature Options Files (*.Chain)");
        if (!f.isEmpty()) { fromCtl(); toCtl(); cf_opts_save(f.toUtf8().constData(), &o_); } });
    connect(applyB, &QPushButton::clicked, this, [this] { apply(); });
    connect(ok, &QPushButton::clicked, this, [this] { apply(); accept(); });
    filling_ = true; toCtl(); filling_ = false;
    dlg_font(this);
}
void ChainFeatDialog::toCtl() {                          /* UpdateData(FALSE) after FUN_1801f79c0 */
    int en[16] = { 0 }; cf_dlg_enable(&o_, en);
    filling_ = true;
    ident_->setChecked(o_.mode == 0); shape_->setChecked(o_.mode != 0);
    perim_->setChecked(o_.perim); scaled_->setChecked(o_.scaled); mirror_->setChecked(o_.mirror); attr_->setChecked(o_.attr);
    col_->setChecked(o_.col_on); lev_->setChecked(o_.lev_on); sty_->setChecked(o_.sty_on); wid_->setChecked(o_.wid_on); view_->setChecked(o_.view_on);
    { int i = perimCmb_->findData(o_.perim_cmp); perimCmb_->setCurrentIndex(i < 0 ? 0 : i); }
    setAttrCombo(styCmb_, o_.sty); setAttrCombo(widCmb_, o_.wid);
    levEd_->setText(QString::number(o_.lev));
    { float rgb[3] = { 0, 0, 0 }; mc_rgb(o_.col, rgb); colSw_->setStyleSheet(QString("background-color: rgb(%1,%2,%3); border: 1px solid #808080;")
          .arg(int(rgb[0] * 255)).arg(int(rgb[1] * 255)).arg(int(rgb[2] * 255))); }
    for (auto *w : std::initializer_list<QWidget *>{ col_, lev_, sty_, wid_, view_ }) w->setEnabled(en[CFE_ATTRS]);
    for (auto *w : std::initializer_list<QWidget *>{ colSel_, colSw_, colEnt_ }) w->setEnabled(en[CFE_COL]);
    for (auto *w : std::initializer_list<QWidget *>{ levSel_, levEd_, levEnt_ }) w->setEnabled(en[CFE_LEV]);
    for (auto *w : std::initializer_list<QWidget *>{ static_cast<QWidget *>(styCmb_), styEnt_ }) w->setEnabled(en[CFE_STY]);
    for (auto *w : std::initializer_list<QWidget *>{ static_cast<QWidget *>(widCmb_), widEnt_ }) w->setEnabled(en[CFE_WID]);
    perim_->setEnabled(en[CFE_SHAPE]); scaled_->setEnabled(en[CFE_SHAPE]); perimCmb_->setEnabled(en[CFE_PERIM_CMB]);
    filling_ = false;
}
void ChainFeatDialog::fromCtl() {                        /* UpdateData(TRUE); FUN_1801f6f40: a style / width picked in its combo -> value + switch */
    if (filling_) return;
    o_.mode = shape_->isChecked() ? 1 : 0;
    o_.perim = perim_->isChecked(); o_.scaled = scaled_->isChecked(); o_.mirror = mirror_->isChecked(); o_.attr = attr_->isChecked();
    o_.col_on = col_->isChecked(); o_.lev_on = lev_->isChecked(); o_.sty_on = sty_->isChecked(); o_.wid_on = wid_->isChecked(); o_.view_on = view_->isChecked();
    o_.perim_cmp = perimCmb_->currentData().toInt();
    bool okn; int lv = levEd_->text().toInt(&okn); if (okn) o_.lev = lv;
    int s = styCmb_->currentData().toInt(), w = widCmb_->currentData().toInt();
    if (s > 0 && s != o_.sty) { o_.sty_on = 1; o_.sty = s; }
    else if (w > 0 && w != o_.wid) { o_.wid_on = 1; o_.wid = w; }
}
void ChainFeatDialog::apply() { fromCtl(); toCtl(); cf_opts_dialog_ok(&o_); }   /* FUN_1801f6e00 (combo 10110's data -> +0x40) */
static void cf_picked_cb(int ok, const ChainFeatOpts *p) { if (ChainFeatDialog::current) ChainFeatDialog::current->picked(ok, p); }
void ChainFeatDialog::startPick(int what) {              /* FUN_1801f7530: AfxSuspendWindow, select_ent, AfxResumeWindow */
    fromCtl(); hide(); cf_pick_start(what, cf_picked_cb); emit pickRequested();
}
void ChainFeatDialog::picked(int ok, const ChainFeatOpts *p) {
    if (ok && p) {
        switch (p->mode) {
        case 0: o_.col = p->col; o_.lev = p->lev; o_.sty = p->sty; o_.wid = p->wid; break;   /* CAttribs::GetValsFromEnt */
        case 1: o_.col = p->col; break; case 2: o_.lev = p->lev; break; case 3: o_.sty = p->sty; break; case 4: o_.wid = p->wid; break;
        }
    }
    toCtl(); show(); raise();
}
void ChainFeatDialog::dump() const {
    printf("    chain feat mode %d perim %d/%d scaled %d mirror %d attr %d col %d/%d lev %d/%d sty %d/%d wid %d/%d view %d | en perim %d scaled %d cmb %d col %d lev %d sty %d wid %d\n",
           o_.mode, o_.perim, o_.perim_cmp, o_.scaled, o_.mirror, o_.attr, o_.col_on, o_.col, o_.lev_on, o_.lev, o_.sty_on, o_.sty, o_.wid_on, o_.wid, o_.view_on,
           perim_->isEnabled(), scaled_->isEnabled(), perimCmb_->isEnabled(), colSel_->isEnabled(), levEd_->isEnabled(), styCmb_->isEnabled(), widCmb_->isEnabled());
}
/* tests: KEY = a control id (9430 / 9431 radios, check boxes 9437 10115 10203 9432 9445 9433 9435 10102 9434: 0 / 1, combos 10110 8990
   10103: the value, 9443: the level text, buttons 10105 10106 12321 1 2: click) through its widget */
bool ChainFeatDialog::testSet(const QString &key, const QString &v) {
    int id = key.toInt(); bool on = v.toInt() != 0;
    auto clickCheck = [&](QAbstractButton *b) { if (!b->isEnabled()) return false; if (b->isChecked() != on) b->click(); return true; };
    auto pickCombo = [&](QComboBox *c) { if (!c->isEnabled()) return false; int i = c->findData(v.toInt()); if (i < 0) return false; c->setCurrentIndex(i); emit c->activated(i); return true; };
    switch (id) {
    case 9430: if (on) ident_->click(); return true;
    case 9431: if (on) shape_->click(); return true;
    case 9437: return clickCheck(perim_); case 10115: return clickCheck(scaled_); case 10203: return clickCheck(mirror_);
    case 9432: return clickCheck(attr_); case 9445: return clickCheck(col_); case 9433: return clickCheck(lev_);
    case 9435: return clickCheck(sty_); case 10102: return clickCheck(wid_); case 9434: return clickCheck(view_);
    case 10110: return pickCombo(perimCmb_); case 8990: return pickCombo(styCmb_); case 10103: return pickCombo(widCmb_);
    case 9443: if (!levEd_->isEnabled()) return false; levEd_->setText(v); emit levEd_->editingFinished(); return true;
    case 10105: case 10106: case 12321: case 1: {
        for (auto *b : findChildren<QPushButton *>()) {
            QString t = b->toolTip().isEmpty() ? b->text() : b->toolTip();
            if ((id == 10105 && t == "Select All") || (id == 10106 && t == "Deselect All") || (id == 12321 && t == "Apply") || (id == 1 && t == "OK")) { b->click(); return true; }
        }
        return false; }
    case 2: reject(); return true;
    case 10109: fromCtl(); toCtl(); return cf_opts_save(v.toUtf8().constData(), &o_);   /* Save / Load with the file name given (no file dialog) */
    case 10108: { fromCtl(); bool r = cf_opts_load(v.toUtf8().constData(), &o_); toCtl(); return r; }
    }
    return false;
}

/* ------------------------------------------------------------------------------------------------ Drill change at point (2299) */
/* ours (default icons): the two legend / toggle pictures with no icon pack - never Mastercam's bitmaps 266 / 268. "Apply to selected
   point": one point marked; "Apply to subsequent points": the marked point and an arrow on to two more */
static QPixmap genApplyPic(bool subsequent, int w, int h) {
    QPixmap pm(w, h); pm.fill(Qt::transparent); QPainter g(&pm); g.setRenderHint(QPainter::Antialiasing);
    const QColor mark(220, 30, 30), pt(30, 120, 120);
    if (!subsequent) { const QPointF c(w / 2.0, h / 2.0); g.setPen(QPen(mark, 1.2)); g.setBrush(Qt::NoBrush); double r = std::min(w, h) / 2.0 - 2; g.drawEllipse(c, r, r); genPlus(g, c, r * 0.55, pt); }
    else {
        const double y = h / 2.0, x0 = w * 0.2, x1 = w * 0.55, x2 = w * 0.85;
        genPlus(g, QPointF(x0, y), std::min(w, h) * 0.18, mark);
        g.setPen(QPen(QColor(20, 20, 20), 1)); g.drawLine(QPointF(x0 + 3, y), QPointF(x2, y));
        QPolygonF t; t << QPointF(x1 + 3, y) << QPointF(x1 - 1, y - 2.5) << QPointF(x1 - 1, y + 2.5); g.setBrush(QColor(20, 20, 20)); g.drawPolygon(t);
        genPlus(g, QPointF(x2, y), std::min(w, h) * 0.14, pt);
    }
    return pm;
}
static QPixmap applyPic(bool subsequent, int w, int h) {   /* the pack's 0x10a (266) / 0x10c (268), keyed 0xc0c0c0 (FUN_1802c93b0); none: ours */
    QPixmap px = keyedPack(subsequent ? 268 : 266);
    return px.isNull() ? genApplyPic(subsequent, w, h) : px;
}
/* template 2299 (188 x 449), its controls by id (decomp: FUN_1802c93b0 / FUN_1802c8fb0 / FUN_18007c1f0 / FUN_1802c8e60; cui_drillchg.c) */
DrillChgDialog::DrillChgDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Drill change at point");
    dlg_font(this);
    auto D = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    setFixedSize(D(0, 0, 188, 449).size());
    auto stat = [&](int x, int y, int w, int h, const char *t) { auto *l = new QLabel(t, this); l->setGeometry(D(x, y - 1, w, h + 2)); return l; };   /* 1 du more above / below: the font's ink (text check) */
    {   auto *a = new QLabel(this); a->setGeometry(D(14, 7, 20, 20)); a->setPixmap(applyPic(false, a->width(), a->height())); w_[263] = a;
        auto *b = new QLabel(this); b->setGeometry(D(14, 25, 15, 13)); b->setPixmap(applyPic(true, b->width(), b->height())); w_[265] = b;
        stat(34, 9, 150, 8, "= Apply to selected point"); stat(34, 27, 150, 8, "= Apply to subsequent points"); }
    static const struct { int chk, edit, tog, lab, y; const char *t; } ROW[6] = {
        { 273, 270, 276, 0, 46, "Jump height" }, { 1349, 279, 1345, 390, 67, "Clearance" }, { 282, 285, 287, 392, 88, "Retract" },
        { 1401, 314, 1100, 394, 109, "Depth" }, { 292, 290, 289, 0, 130, "Feedrate" }, { 1411, 316, 294, 0, 151, "Dwell" } };
    for (int k = 0; k < 6; k++) {
        auto *c = new QCheckBox(ROW[k].t, this); c->setGeometry(D(13, ROW[k].y, 74, 10)); w_[ROW[k].chk] = c;
        const int id = ROW[k].chk; connect(c, &QCheckBox::clicked, this, [this, id] { if (!filling_) { dcp_click(id); refresh(); } });
        auto *e = new QLineEdit(this); e->setGeometry(D(92, ROW[k].y - 2, 40, 14)); w_[ROW[k].edit] = e;
        const int eid = ROW[k].edit; connect(e, &QLineEdit::editingFinished, this, [this, e, eid] { if (filling_) return; bool ok; double v = e->text().toDouble(&ok); if (ok) dcp_set(eid, v); refresh(); });
        auto *t = new QPushButton(this); t->setGeometry(D(137, ROW[k].y - 2, 14, 14)); w_[ROW[k].tog] = t;
        const int tid = ROW[k].tog; connect(t, &QPushButton::clicked, this, [this, tid] { dcp_click(tid); refresh(); });
        if (ROW[k].lab) w_[ROW[k].lab] = stat(156, ROW[k].y + 1, 24, 8, "Abs");
    }
    {   auto *c = new QCheckBox("Stop", this); c->setGeometry(D(13, 172, 60, 10)); w_[1355] = c; connect(c, &QCheckBox::clicked, this, [this] { if (!filling_) { dcp_click(1355); refresh(); } });
        auto *cl = new QPushButton("Coolant", this); cl->setGeometry(D(13, 192, 50, 14)); w_[378] = cl; cl->setToolTip("run_coolant_dialog: NOT PORTED");
        auto *g = new QGroupBox(this); g->setGeometry(D(6, 209, 176, 185));
        auto *m = new QCheckBox("Manual Entry", this); m->setGeometry(D(13, 218, 80, 10)); w_[297] = m; connect(m, &QCheckBox::clicked, this, [this] { if (!filling_) { dcp_click(297); refresh(); } });
        auto *te = new QLineEdit(this); te->setGeometry(D(13, 234, 160, 95)); te->setAlignment(Qt::AlignLeft | Qt::AlignTop); w_[299] = te;
        connect(te, &QLineEdit::editingFinished, this, [this, te] { if (!filling_) { dcp_set_text(te->text().toUtf8().constData()); refresh(); } });
        auto *g1 = new QGroupBox(this); g1->setGeometry(D(13, 334, 67, 55)); auto *g2 = new QGroupBox(this); g2->setGeometry(D(88, 334, 86, 42)); (void)g; (void)g1; (void)g2;
        static const struct { int id, x, y; const char *t; } RB[5] = { { 301, 18, 343, "Before" }, { 303, 18, 357, "With" }, { 305, 18, 371, "After" }, { 307, 93, 343, "As comment" }, { 309, 93, 357, "As code" } };
        for (const auto &r : RB) { auto *b = new QRadioButton(r.t, this); b->setGeometry(D(r.x, r.y, 60, 10)); b->setAutoExclusive(false); w_[r.id] = b;
            const int id = r.id; connect(b, &QRadioButton::clicked, this, [this, id] { if (!filling_) { dcp_click(id); refresh(); } }); }
        auto *cc = new QCheckBox(this); cc->setGeometry(D(13, 404, 10, 10)); w_[311] = cc; connect(cc, &QCheckBox::clicked, this, [this] { if (!filling_) { dcp_click(311); refresh(); } });
        auto *ct = new QPushButton("Canned &Text", this); ct->setGeometry(D(28, 403, 54, 14));   /* 50 du in the template: 4 more for the UI font (text check) */ w_[312] = ct; ct->setToolTip("CannedTextDialog: NOT PORTED");
    }
    auto *ok = new QPushButton("OK", this); ok->setGeometry(D(67, 425, 36, 18)); ok->setObjectName("ok"); ok->setDefault(true);
    auto *cn = new QPushButton("Cancel", this); cn->setGeometry(D(106, 425, 36, 18)); cn->setObjectName("cancel");
    auto *hp = new QPushButton("Help", this); hp->setGeometry(D(145, 425, 36, 18)); hp->setEnabled(false);
    connect(ok, &QPushButton::clicked, this, [this] { for (int id : { 270, 279, 285, 314, 290, 316 }) if (auto *e = qobject_cast<QLineEdit *>(w_[id]); e && e->isModified()) { bool k; double v = e->text().toDouble(&k); if (k) dcp_set(id, v); }
        if (auto *te = qobject_cast<QLineEdit *>(w_[299]); te && te->isModified()) dcp_set_text(te->text().toUtf8().constData());
        accept(); });   /* OK: MainWindow's finished -> dcp_ok(1) */
    connect(cn, &QPushButton::clicked, this, [this] { reject(); });
    refresh();
}
void DrillChgDialog::refresh() {
    filling_ = true;
    static const int CHK[6] = { 273, 1349, 282, 1401, 292, 1411 }, ED[6] = { 270, 279, 285, 314, 290, 316 }, TG[6] = { 276, 1345, 287, 1100, 289, 294 };
    for (auto it = w_.begin(); it != w_.end(); ++it) if (it.key() != 263 && it.key() != 265 && it.key() != 390 && it.key() != 392 && it.key() != 394) it.value()->setEnabled(dcp_enabled(it.key()) != 0);
    for (int k = 0; k < 6; k++) {
        qobject_cast<QCheckBox *>(w_[CHK[k]])->setChecked(dcp.chk[k]);
        auto *e = qobject_cast<QLineEdit *>(w_[ED[k]]); if (!e->hasFocus()) { e->setText(QString::number(dcp.val[k], 'f', 4)); e->setModified(false); }
        auto *t = qobject_cast<QPushButton *>(w_[TG[k]]); QPixmap px = applyPic(dcp.tog[k] != 0, t->width() - 4, t->height() - 4);   /* FUN_1802c99d0 */
        t->setIcon(QIcon(px)); t->setIconSize(px.size()); t->setToolTip(dcp.tog[k] ? "Apply to subsequent points" : "Apply to selected point");
    }
    for (int k = 0; k < 3; k++) qobject_cast<QLabel *>(w_[390 + 2 * k])->setText(dcp.inc[k] ? "Incr" : "Abs");   /* 2553 / 2552 (FUN_1802c8e60) */
    qobject_cast<QCheckBox *>(w_[1355])->setChecked(dcp.stop); qobject_cast<QCheckBox *>(w_[297])->setChecked(dcp.man); qobject_cast<QCheckBox *>(w_[311])->setChecked(dcp.canned);
    { auto *te = qobject_cast<QLineEdit *>(w_[299]); if (!te->hasFocus()) { te->setText(QString::fromUtf8(dcp.man_text)); te->setModified(false); } }
    for (int k = 0; k < 3; k++) qobject_cast<QRadioButton *>(w_[301 + 2 * k])->setChecked(dcp.man_pos == k);
    qobject_cast<QRadioButton *>(w_[307])->setChecked(!dcp.man_code); qobject_cast<QRadioButton *>(w_[309])->setChecked(dcp.man_code != 0);
    filling_ = false;
}

/* ------------------------------------------------------------------------------------------------ Select drill operations (320) */
/* template 320 (224 x 265): static 550, the op tree 1987 (ours: a list of the part's opcode-2 ops with check marks - the tree's own items
   (machine group / toolpath group nodes, OpMgr tree) NOT PORTED), group 540 "Subprogram" with 541 Absolute / 542 Incremental, OK / Cancel / Help */
SelOpDialog::SelOpDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Select drill operations");
    dlg_font(this);
    auto D = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    setFixedSize(D(0, 0, 224, 265).size());
    auto *l = new QLabel("Select operations", this); l->setGeometry(D(8, 11, 208, 9));
    list_ = new QListWidget(this); list_->setGeometry(D(9, 26, 208, 159));
    connect(list_, &QListWidget::itemChanged, this, [this](QListWidgetItem *it) { if (filling_) return; int r = list_->row(it); if ((it->checkState() == Qt::Checked) != (dsub.sel[r] != 0)) dsub_toggle(r); });
    auto *g = new QGroupBox("Subprogram", this); g->setGeometry(D(11, 194, 90, 39)); (void)g;
    abs_ = new QRadioButton("Absolute", this); abs_->setGeometry(D(16, 205, 70, 10)); inc_ = new QRadioButton("Incremental", this); inc_->setGeometry(D(16, 218, 70, 10));
    connect(abs_, &QRadioButton::toggled, this, [this](bool on) { if (!filling_ && on) dsub.status = 1; });
    connect(inc_, &QRadioButton::toggled, this, [this](bool on) { if (!filling_ && on) dsub.status = 2; });
    auto *ok = new QPushButton("OK", this); ok->setGeometry(D(103, 240, 36, 18)); ok->setObjectName("ok"); ok->setDefault(true);
    auto *cn = new QPushButton("Cancel", this); cn->setGeometry(D(142, 240, 36, 18)); cn->setObjectName("cancel");
    auto *hp = new QPushButton("Help", this); hp->setGeometry(D(181, 240, 36, 18)); hp->setEnabled(false);
    connect(ok, &QPushButton::clicked, this, [this] { accept(); });   /* MainWindow's finished -> dsub_ok */
    connect(cn, &QPushButton::clicked, this, [this] { reject(); });
    refresh();
}
void SelOpDialog::refresh() {
    filling_ = true;
    if (list_->count() != dsub.n) { list_->clear();
        for (int k = 0; k < dsub.n; k++) { const Op &o = F.ops[dsub.op[k]]; auto *it = new QListWidgetItem(QString("%1%2%3").arg(o.id).arg(o.comment[0] ? " - " : "").arg(QString::fromLatin1(o.comment))   /* the op id and comment (the tree's own item text NOT PORTED) */, list_);
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable); } }
    for (int k = 0; k < dsub.n && k < list_->count(); k++) list_->item(k)->setCheckState(dsub.sel[k] ? Qt::Checked : Qt::Unchecked);
    abs_->setChecked(dsub.status == 1); inc_->setChecked(dsub.status != 1);
    filling_ = false;
}
