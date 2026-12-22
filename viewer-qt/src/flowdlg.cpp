#include "flowdlg.h"
#include "bpdlg.h"
#include "chaindlg.h"
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QGroupBox>
#include <QEventLoop>
#include <cstdio>
#include "core_ui/core_ui.h"

/* mcmsurfres dialog 141 "Flowline data" (127 x 172 dialog units; exports/mcmsurfres_dialogs.tsv) */
static const struct { int id, x, y, w, h; const char *text; } FLOW_141[] = {
    { 558, 10, 5, 105, 96, "Flip" }, { 520, 34, 13, 52, 18, "Offset" }, { 522, 34, 35, 52, 18, "Cut direction" },
    { 524, 34, 57, 52, 18, "Step direction" }, { 526, 34, 79, 52, 18, "Start" }, { 559, 10, 110, 51, 8, "Edge tolerance:" },
    { 518, 65, 107, 40, 14, "" }, { 637, 34, 125, 52, 18, "Plot edges" }, { 2, 4, 147, 36, 18, "Cancel" }, { 1, 45, 147, 36, 18, "OK" },
    { 9, 86, 147, 36, 18, "Help" }, { 0, 0, 0, 0, 0, nullptr } };

/* CEditFlow (message map 0x1803f0390): 520 Offset f ^= 2 (asm @180037300), 522 Cut direction f ^= 1 (FUN_180037240; with the classic
   engine and F != 0 warning 283 instead - the classic body is not ported, so not reachable here), 524 Step direction G ^= 2
   (@1800373a0), 526 Start G ^= 1 (@180037370), 518 the edge tolerance (MCReal, UpdateData on kill focus), 637 Plot edges
   (FUN_180066a30 -> FUN_180057d50, formats/surf_flowline.md N 3: cui_flow_plot), 9 Help (greyed), OK post 0x8028(1),
   Cancel post 0x8028(0). Every toggle and OnInitDialog redraw the lines and arrows (FUN_180037110 + FUN_180037b90: cui_flow_preview) */
FlowDataDlg::FlowDataDlg(QWidget *parent) : FloatDlg("Flowline data", parent) {
    setObjectName("flowData");
    setBodySize(chainDu(this, 0, 0, 127, 172).size());
    QWidget *b = body();
    for (int i = 0; FLOW_141[i].text; i++) {
        const auto &c = FLOW_141[i]; QRect r = chainDu(this, c.x, c.y, c.w, c.h);
        switch (c.id) {
        case 558: { auto *g = new QGroupBox(c.text, b); g->setGeometry(r); g->lower(); break; }
        case 559: { auto *l = new QLabel(c.text, b); l->setGeometry(r.adjusted(0, 0, 10, 4)); break; }
        case 518: tol_ = new QLineEdit(b); tol_->setObjectName("flow518"); tol_->setGeometry(r); break;
        default: {
            auto *p = new QPushButton(c.text, b); p->setGeometry(r); p->setObjectName(QString("flow%1").arg(c.id));
            int id = c.id;
            if (id == 520) connect(p, &QPushButton::clicked, this, [this] { F_ ^= 2; show_(); });
            if (id == 522) connect(p, &QPushButton::clicked, this, [this] { F_ ^= 1; show_(); });
            if (id == 524) connect(p, &QPushButton::clicked, this, [this] { G_ ^= 2; show_(); });
            if (id == 526) connect(p, &QPushButton::clicked, this, [this] { G_ ^= 1; show_(); });
            if (id == 1) { p->setDefault(true); connect(p, &QPushButton::clicked, this, [this] { finish(1); }); }
            if (id == 2) connect(p, &QPushButton::clicked, this, [this] { finish(0); });
            if (id == 9) p->setEnabled(false);
            if (id == 637) { plot_ = p; connect(p, &QPushButton::clicked, this, [this] {   /* FUN_180066a30 -> FUN_180057d50: no erase, no redraw of the arrows */
                int n = cui_flow_plot(); if (n < 0) setToolTip(QString("Plot edges: %1").arg(cui_flow_err)); if (redraw) redraw(); }); }
        }
        }
    }
    connect(this, &FloatDlg::closeClicked, this, [this] { finish(0); });
    bp_widget_font(this);
    hide();
}
int FlowDataDlg::run(int *F, int *G, double *E, int ndrive) {
    F_ = *F; G_ = *G; ndrive_ = ndrive; result_ = -1;
    tol_->setText(QString::number(*E, 'f', 4));
    QWidget *p = parentWidget();
    (void)p; adjustSize(); place_mc_dialog(this);       /* CEditFlow OnInitDialog FUN_1800373d0 (mcmsurf) -> MCDialog::OnInitDialog's place (UI-1b) */
    show(); raise(); show_();
    QEventLoop loop;
    while (result_ < 0 && isVisible()) loop.processEvents(QEventLoop::WaitForMoreEvents);
    hide();
    cui_flow_preview(-1, 0); if (redraw) redraw();                     /* FUN_180037110: EraseArrows */
    if (result_ < 0) result_ = 0;
    if (result_) { *F = F_; *G = G_; bool ok = false; double e = tol_->text().toDouble(&ok); if (ok) *E = e; }   /* FUN_180037130 */
    return result_;
}
void FlowDataDlg::show_() {
    int n = cui_flow_preview(F_ & 3, G_);
    setToolTip(n < 0 ? QString("Flowline data display: %1").arg(cui_flow_err) : QString());
    if (redraw) redraw();
}
void FlowDataDlg::finish(int ok) { result_ = ok; hide(); }
void FlowDataDlg::dump() const {
    printf("    flowdata F %d G %d tol '%s' drives %d arrows %d\n", F_, G_, tol_->text().toUtf8().constData(), ndrive_, cui_flow_arrows());
}
