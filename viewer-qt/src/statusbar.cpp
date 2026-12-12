/* The status bar's Z group and CPLANE / TPLANE / WCS popups (formats/statusbar.md). Layout: ribbonuires IDR_BCGP_RIBBON_XML <STATUS_BAR>
   (X 54193, Y 54194; group { Select Z Depth 54195, Set Z Depth 54196 }; Separator; group { CPlane 2D/3D 54189 }, { CPLANE 54190 },
   { TPLANE 54191 }, { WCS 54192 }; Separator; group { the display buttons 54197..54202 }). The panes are made by ribbonui.dll's
   RibbonStatusBar FUN_1800931f0 (~/mastercam-re/ghidra_ribbon); their texts come from mastercam.dll. */
#include "mainwindow.h"
#include "viewwidget.h"
#include <QStatusBar>
#include <QLabel>
#include <QToolButton>
#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QWidgetAction>
#include <QFrame>
#include <cstdio>
#include <functional>
#include "core_bridge.h"
extern "C" {
#include "scene.h"
}
#include "core_ui/core_ui.h"

/* <ELEMENT_NAME>Separator</ELEMENT_NAME> <HORZ>FALSE</HORZ>: a vertical line */
static QFrame *vsep() { auto *f = new QFrame; f->setFrameShape(QFrame::VLine); f->setFrameShadow(QFrame::Sunken); return f; }

/* The Z group (formats/statusbar.md 1).
   - 54195 IDC_StatusBarSelectZDepthButton (tooltip "Select Z Depth", XML): a plain CBCGPRibbonButton (FUN_1800931f0) whose FT command is
     OnScreenZDepth (the Home tab's 53421); its face = the AutoCursor bar's third label + ":" with '&' removed (mastercam.dll FUN_1803b2f40,
     DAT_1805b5e78 ":") = "Z:".
   - 54196 IDC_StatusBarSetZDepthButton (tooltip "Set Z Depth"): a RibbonPopupButton (+0x308 = 0) whose one sub-item is a copy of the Home
     tab's Z combo 53422 made a RibbonZDepthComboBox (+0x7c0 = 1, AddSubItem), SetDefaultCommand(0) - a click opens the popup with the combo.
     Its face = "%.5f" (DAT_18062ed6c) of the AutoCursor point's Z, 0 when |Z| <= tol (FUN_1803b2d90 via the controller slot +0x68 =
     FUN_18007ad10 -> FUN_180093840): set in the cursorWorld handler (mainwindow.cpp). The combo = the Home tab's (Cnc::ZDepthComboBoxManager:
     its text make_mcreal_str of ConstrDepth FUN_1800d50b0, a typed value -> ConstrDepth + NotifyUserApp(0xd) FUN_1800d5c70 = zd_set). Not
     ported, as on the Home tab: its ExpressionEvaluator (FUN_1800d59e0), its context menu (core menu 0x63b0, FUN_1800d5570) and its MRU
     list "ZDepth" (FUN_1800d5d10). */
void MainWindow::buildStatusZ(QStatusBar *sb) {
    int h = sx_->sizeHint().height();                    /* the bar keeps its height (the view's size must not change) */
    zSel_ = new QToolButton; zSel_->setAutoRaise(true); zSel_->setText("Z:"); zSel_->setToolTip("Select Z Depth"); zSel_->setFixedHeight(h);
    connect(zSel_, &QToolButton::clicked, this, [this] { mcFunction("OnScreenZDepth", false); });
    zSet_ = new QToolButton; zSet_->setAutoRaise(true); zSet_->setText("0.00000"); zSet_->setToolTip("Set Z Depth"); zSet_->setFixedHeight(h);
    zSet_->setMinimumWidth(80); zSet_->setPopupMode(QToolButton::InstantPopup);
    auto *m = new QMenu(zSet_); auto *wa = new QWidgetAction(m);
    zCombo_ = new QComboBox; zCombo_->setEditable(true); zCombo_->setToolTip("Set Z Depth"); zCombo_->setFixedWidth(90);
    wa->setDefaultWidget(zCombo_); m->addAction(wa); zSet_->setMenu(m);
    connect(zCombo_->lineEdit(), &QLineEdit::returnPressed, this, [this, m] {
        bool ok = false; double v = zCombo_->currentText().toDouble(&ok);
        if (ok) view_->withGL([v] { zd_set(v); });
        m->hide(); refreshAll(); syncHome(); });
    homeCombos_.append({ 53422, zCombo_ });             /* syncHome shows ConstrDepth in it as in the Home tab's */
    sb->addWidget(zSel_); sb->addWidget(zSet_);
    sb->addWidget(vsep());                                /* the first Separator */
}

/* The plane popups (formats/statusbar.md 2): RibbonPlanePopupButton 54190 / 54191 / 54192 (+0x310 = 1 CPLANE / 2 TPLANE / 3 WCS; their
   tooltips: the XML's). FUN_180076980 gives each an empty sub-item (the dropdown arrow); a click runs FUN_180076c20 (planePopup). */
void MainWindow::buildStatusPlanes(QStatusBar *sb) {
    static const char *tip[3] = { "CPLANE", "TPLANE", "WCS" };
    for (int i = 0; i < 3; i++) {
        auto *b = new QToolButton; b->setAutoRaise(true); b->setToolTip(tip[i]); b->setFixedHeight(sx_->sizeHint().height());
        b->setPopupMode(QToolButton::InstantPopup);
        auto *m = new QMenu(b); b->setMenu(m);            /* the sub-item: the dropdown indicator; the menu is filled as it opens */
        connect(m, &QMenu::aboutToShow, this, [this, i] { planePopup(i); });
        connect(m, &QMenu::triggered, this, [this, i](QAction *a) { planePick(i, a); });
        b->setText(planeFace(i)); sb->addWidget(b); splab_[i] = b;
    }
    sb->addWidget(vsep());                                /* the second Separator */
}

/* The face text FUN_1800769f0: the label (+0x308) longer than 13 characters -> its first 12 + "\x85" (FUN_180076b60, DAT_1800cc828), then
   ribbonuires string 205 "CPLANE: %1!s!" / 207 "TPLANE: %1!s!" / 206 "WCS: %1!s!". The label: RepaintActivePlaneInfo 0x1802c8f00 ->
   GetPlaneDescription 0x1802b6cf0 = the active plane's name, opmanres 4016 "Undefined" when it is not found (cui_planes.c sbp_label). */
QString MainWindow::planeFace(int i) const {
    static const int ty[3] = { 0, 1, 3 }; static const char *fmt[3] = { "CPLANE: %1", "TPLANE: %1", "WCS: %1" };
    QString l = QString::fromUtf8(qc_sbp_label(ty[i]));
    if (l.size() > 13) l = l.left(12) + QChar(0x2026);
    return QString(fmt[i]).arg(l);
}

/* FUN_180076c20: a menu - ribbonuires 204 "Named" (MF_POPUP: the planes after the first seven, manager slot 1 FUN_1800a9000; greyed by
   position, 0x401, when there are none), a separator, the first seven planes (slot 2 FUN_1800a9420); the item whose name = the label
   (+0x308) checked (CheckMenuItem MF_CHECKED); TrackPopupMenu(TPM_RETURNCMD | TPM_NONOTIFY) at (the pane's left, top - 4); the picked id
   -> slot 3 / 4 / 5 by the type (cui_planes.c sbp_select), then update_graphics */
static void planeMenu(QMenu *m, int ty) {
    m->clear(); QString cur = QString::fromUtf8(qc_sbp_label(ty));
    auto add = [&](QMenu *to, int id) { QString n = QString::fromUtf8(qc_plane_name(id)); QAction *a = to->addAction(n); a->setData(id);
                                        if (n == cur) { a->setCheckable(true); a->setChecked(true); } };
    int ids[512]; int n = qc_sbp_rows(1, ids, 512);
    QMenu *named = m->addMenu("Named"); for (int k = 0; k < n; k++) add(named, ids[k]);
    named->menuAction()->setEnabled(n > 0);
    m->addSeparator();
    n = qc_sbp_rows(0, ids, 512); for (int k = 0; k < n; k++) add(m, ids[k]);
}
static const int kPlaneType[3] = { 0, 1, 3 };
/* (the menu's place: Qt's, below / above the button as the screen allows - TrackPopupMenu's (left, top - 4) NOT PORTED) */
void MainWindow::planePopup(int i) { if (splab_[i]) planeMenu(splab_[i]->menu(), kPlaneType[i]); }
void MainWindow::planePick(int i, QAction *a) {
    int id = a && a->data().isValid() ? a->data().toInt() : 0;
    if (id) { view_->withGL([i, id] { qc_sbp_select(kPlaneType[i], id); }); refreshAll(); }
}

/* tests (testhooks.cpp): sbdump - the panes' texts and the display buttons' states; sbzsel - click Select Z Depth; sbzset:V - type V in the
   Set Z Depth popup's combo + Enter; sbplane:I - the popup I's (0 CPLANE / 1 TPLANE / 2 WCS) menu items; sbplane:I,ID - pick plane ID in it;
   sbshade:K - click display button K (0 Wireframe .. 5 Translucency) */
void MainWindow::statusTest(const QString &st, const QString &arg) {
    if (st == "sbdump") {
        printf("    status: [%s] [%s] [%s|%s] [%s] [%s] [%s] [%s] shade", sx_->text().toUtf8().constData(), sy_->text().toUtf8().constData(),
               zSel_->text().toUtf8().constData(), zSet_->text().toUtf8().constData(), d3_->text().toUtf8().constData(),
               splab_[0]->text().toUtf8().constData(), splab_[1]->text().toUtf8().constData(), splab_[2]->text().toUtf8().constData());
        for (int k = 0; k < 6; k++) printf(" %d%s", shade_[k]->isChecked(), shade_[k]->isEnabled() ? "" : "d");
        printf(" render_cfg %d wire_flags %d constr_depth %.4f\n", scene_render_cfg(), wire_flags, constr_depth);
    } else if (st == "sbzsel") { zSel_->click(); printf("    (sbzsel) prompt \"%s\"\n", cam_msg); }
    else if (st == "sbzset") { zCombo_->lineEdit()->setText(arg); emit zCombo_->lineEdit()->returnPressed(); printf("    (sbzset %s) constr_depth %.4f\n", arg.toUtf8().constData(), constr_depth); }
    else if (st == "sbplane") {
        QStringList v = arg.split(','); int i = v.value(0).toInt(); if (i < 0 || i > 2) return;
        if (v.size() > 1) { int id = v.value(1).toInt(); view_->withGL([i, id] { qc_sbp_select(kPlaneType[i], id); }); refreshAll();
                            printf("    (sbplane %d,%d) %s / %s / %s\n", i, id, splab_[0]->text().toUtf8().constData(), splab_[1]->text().toUtf8().constData(), splab_[2]->text().toUtf8().constData()); return; }
        QMenu *m = new QMenu; planeMenu(m, kPlaneType[i]);
        std::function<void(QMenu *, int)> dump = [&](QMenu *mm, int d) {
            for (QAction *a : mm->actions()) {
                if (a->isSeparator()) { printf("    (sbmenu) %*s----\n", d * 2, ""); continue; }
                printf("    (sbmenu) %*s%s%s%s%s\n", d * 2, "", a->isChecked() ? "[x] " : "", a->text().toUtf8().constData(), a->isEnabled() ? "" : " (grey)", a->menu() ? " >" : "");
                if (a->menu()) dump(a->menu(), d + 1);
            }
        };
        printf("    (sbplane %d) menu:\n", i); dump(m, 0); delete m;
    } else if (st == "sbshade") { int k = arg.toInt(); if (k >= 0 && k < 6) shade_[k]->click(); }
}
