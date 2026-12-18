#include "ltooldlg.h"
#include "bpdlg.h"
#include "textfit.h"
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QPainter>
#include <QPixmap>

/* LATHETOOLCLASS::MakeBitmap 0x180180bc0: white square with a black frame, the polygons with a black 1-pixel pen (cui_ltoollib.inc llb_picture) */
QIcon latheToolIcon(int row, bool library) {
    static LtlPicture p; if (library) lts_row_picture(row, &p); else ltl_row_picture(row, &p);
    if (!p.size) return QIcon();
    QPixmap px(p.size, p.size); px.fill(Qt::white); QPainter g(&px);
    g.setPen(Qt::black); g.drawRect(0, 0, p.size - 1, p.size - 1);
    auto poly = [&](int (*q)[2], int n, const float *c) { if (n < 1) return; QPolygon a; for (int k = 0; k < n; k++) a << QPoint(q[k][0], q[k][1]);
        g.setBrush(QColor::fromRgbF(c[0], c[1], c[2])); g.drawPolygon(a); };
    if (!p.nh && !p.ni) { g.setBrush(QColor(255, 0, 0)); g.drawRect(5, 5, p.size - 11, p.size - 11); }
    else { poly(p.h, p.nh, p.hc); poly(p.i, p.ni, p.ic); }
    if (p.tick) { g.setPen(QPen(QColor(0, 0xc0, 0), 3)); g.drawLine(p.t[0][0], p.t[0][1], p.t[1][0], p.t[1][1]); g.drawLine(p.t[1][0], p.t[1][1], p.t[2][0], p.t[2][1]); }
    g.end(); return QIcon(px);
}

/* template 2542 (503 x 366 du): the library path 5323, the library button 25079 (a picture, 0x15a7; here the standard open icon), the list 25463, Filter...
   25193 (the filter dialog FUN_18016e5a0 is not ported: greyed), Filter Active 25194, OK / Cancel; Help is left out as on the other sheets */
LatheToolDialog::LatheToolDialog(QWidget *parent) : FloatDlg("Tool Selection", parent) {
    setObjectName("ltsel");
    QRect pg = chainDu(this, 0, 0, 503, 366); setBodySize(QSize(pg.width() + 8, pg.height() + 8));
    QWidget *b = new QWidget(body()); b->setGeometry(4, 4, pg.width(), pg.height());
    lib_ = new QLabel(b); lib_->setGeometry(chainDu(this, 10, 12, 130, 16));
    auto *nl = new QPushButton(b); nl->setGeometry(chainDu(this, 152, 12, 25, 18)); nl->setIcon(style()->standardIcon(QStyle::SP_DialogOpenButton)); nl->setToolTip("New Library");
    connect(nl, &QPushButton::clicked, this, [this] {          /* OnChangeLibrary 0x1801bc410: mccoreres 25549, filter 2794 / 173 */
        QString p = QFileDialog::getOpenFileName(this, "Select tool library:", QString::fromUtf8(lts_library()), "Mastercam Tool Files (*.tooldb *.Tooldb *.TOOLDB);;All Files (*)");
        if (!p.isEmpty()) { QByteArray u = p.toUtf8(); run([u] { lts_set_library(u.constData()); }); } });
    list_ = new QTableWidget(0, 5, b); list_->setGeometry(chainDu(this, 7, 40, 372, 309));
    QStringList h; for (int k = 0; k < 5; k++) h << QString::fromUtf8(lts_col_name(k));
    list_->setHorizontalHeaderLabels(h); list_->verticalHeader()->hide(); list_->setSelectionBehavior(QAbstractItemView::SelectRows);
    list_->setSelectionMode(QAbstractItemView::SingleSelection); list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    connect(list_, &QTableWidget::currentCellChanged, this, [this](int r, int, int, int) { if (!filling_) lts_pick(r); });
    connect(list_, &QTableWidget::cellDoubleClicked, this, [this](int r, int) { if (!filling_) run([r] { lts_pick(r); lts_ok(); }); });   /* OnDoubleClickLibList 0x1801bca10 */
    auto *fb = new QPushButton("&Filter...", b); fb->setGeometry(chainDu(this, 394, 94, 50, 14)); fb->setEnabled(false);
    filt_ = new QCheckBox("Filter Active", b); filt_->setGeometry(chainDu(this, 394, 114, 66, 10));
    connect(filt_, &QCheckBox::clicked, this, [this](bool on) { if (!filling_) run([on] { lts_set_filter(on); }); });
    auto *ok = new QPushButton("OK", b); ok->setGeometry(chainDu(this, 383, 331, 36, 18)); connect(ok, &QPushButton::clicked, this, [this] { run([] { lts_ok(); }); });
    auto *ca = new QPushButton("Cancel", b); ca->setGeometry(chainDu(this, 422, 331, 36, 18)); connect(ca, &QPushButton::clicked, this, [this] { run([] { lts_cancel(); }); });
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { lts_cancel(); }); });
    bp_widget_font(this);
}
void LatheToolDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void LatheToolDialog::refresh() {
    if (!lts_show) return;
    filling_ = true;
    QString p = QString::fromUtf8(lts_library()); setTitle("Tool Selection - " + p);    /* SetDialogTitle 0x1801bd7d0: 4804 + separator + path */
    lib_->setText(lib_->fontMetrics().elidedText(p, Qt::ElideMiddle, lib_->width())); lib_->setToolTip(p);
    filt_->setChecked(lts_filter_on() != 0);
    int n = lts_rows(); list_->setRowCount(n);
    for (int r = 0; r < n; r++) for (int k = 0; k < 5; k++) { char t[200]; lts_cell(r, k, t, sizeof t); auto *it = new QTableWidgetItem(QString::fromUtf8(t)); if (!k) it->setIcon(latheToolIcon(r, true)); list_->setItem(r, k, it); }
    TextFit::fitColumns(list_);
    if (lts_row >= 0) list_->selectRow(lts_row); else { list_->setCurrentCell(-1, -1); list_->clearSelection(); }
    filling_ = false;
}
