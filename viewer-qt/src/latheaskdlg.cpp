// latheaskdlg.cpp - see latheaskdlg.h. Both dialogs are modeless in Mastercam (get_event waits for their buttons while the view can be moved); here they
// stay in front of the main window, which takes no command meanwhile (g_regen_busy), but its view can be zoomed and moved.
#include <QDialog>
#include <QEventLoop>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QThread>
#include <QStyle>
#include "latheaskdlg.h"
#include "mainwindow.h"
#include "viewwidget.h"
#include "regenprogress.h"
#include "chaindlg.h"
#include "textfit.h"
extern "C" {
#include "core_ui/core_ui.h"
#include "lathe_rapid.h"
}
extern bool g_qt_scripting, g_regen_busy; extern MainWindow *g_mw;
QPointer<QWidget> g_ask_allow;                            // InputHold lets this window's input through (regenprogress.h)

namespace {
struct AskDlg : QDialog {
    int result = 0;
    AskDlg(QWidget *parent, int esc) : QDialog(parent), esc_(esc) { result = esc; setFont(TextFit::dialogFont(font())); }
    void button(const char *t, int x, int y, int w, int h, int id, bool def) {
        auto *b = new QPushButton(t, this); b->setFont(font()); b->setGeometry(chainDu(nullptr, x, y, w, h)); b->setAutoDefault(false); b->setDefault(def);
        if (id) connect(b, &QPushButton::clicked, this, [this, id] { result = id < 0 ? 0 : id; hide(); }); else b->setEnabled(false);
    }
    void text(const QString &t, int x, int y, int w, int h) { auto *l = new QLabel(t, this); l->setFont(font()); l->setWordWrap(true); l->setAlignment(Qt::AlignLeft | Qt::AlignTop); l->setGeometry(chainDu(nullptr, x, y, w, h)); }
    void icon(int x, int y) { auto *l = new QLabel(this); l->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(32, 32)); l->setGeometry(chainDu(nullptr, x, y, 38, 35)); }
    void reject() override { result = esc_; hide(); }
private:
    int esc_;
};
int ask(LatheAsk *q) {
    AskDlg d(g_mw, q->kind == LATHE_ASK_CLEARANCE ? LATHE_ASK_QUIT : 0); QRect r;
    d.setWindowTitle(QString::fromUtf8(q->caption));
    if (q->kind == LATHE_ASK_CLEARANCE) {                 // 2449, 175 x 103; no default button in the template but Help's style
        r = chainDu(nullptr, 0, 0, 175, 103); d.icon(7, 7); d.text(QString::fromUtf8(q->text), 51, 8, 117, 34);
        d.button("&Select New Point", 7, 46, 84, 14, LATHE_ASK_SELECT, false); d.button("&Ignore Warning", 7, 64, 84, 14, LATHE_ASK_IGNORE, false);
        d.button("&Quit Toolpath", 7, 82, 84, 14, LATHE_ASK_QUIT, false); d.button("&Help", 134, 82, 36, 18, 0, false);
    } else {                                              // 2450, 170 x 101; OK is the default button (BS_DEFPUSHBUTTON)
        r = chainDu(nullptr, 0, 0, 170, 101); d.icon(7, 7); d.text(QString::fromUtf8(q->text), 55, 11, 108, 60);
        d.button("&OK", 48, 76, 36, 18, 1, true); d.button("&Cancel", 89, 76, 36, 18, -1, false);
    }
    d.setFixedSize(r.width(), r.height()); d.setObjectName("latheAsk");
    g_ask_allow = &d; d.show(); d.raise(); d.activateWindow();
    QEventLoop loop;
    while (d.isVisible()) loop.processEvents(QEventLoop::WaitForMoreEvents);
    g_ask_allow = nullptr;
    return d.result;
}
int onGui(LatheAsk *q) {
    const bool busy0 = g_regen_busy; g_regen_busy = true;
    QList<QPointer<QWidget>> hid;                         // the progress window: it would keep the view from the pick
    for (QWidget *w : QApplication::topLevelWidgets()) if (dynamic_cast<RegenProgress *>(w) && w->isVisible()) { hid << w; w->hide(); }
    if (g_mw->view()) g_mw->view()->reGL();
    g_mw->redrawView();
    int a;
    if (q->kind == LATHE_ASK_WARNING || q->kind == LATHE_ASK_NOTE) { cui_message(q->caption, "%s", q->text); a = 1; }   // post_warning
    else a = ask(q);
    if (a == LATHE_ASK_SELECT && q->kind == LATHE_ASK_CLEARANCE) {
        lq_pick_start(); g_mw->refreshAll(); g_ask_allow = g_mw;
        QEventLoop loop;
        while (lq_pick == 1) loop.processEvents(QEventLoop::WaitForMoreEvents);
        g_ask_allow = nullptr;
        if (!lq_pick_end(q)) a = LATHE_ASK_SELECT_NONE;
        cui_status_text("Computing rapid moves between contours...");   /* mclatheres 4734 (0x127e) */
        g_mw->refreshAll();
    }
    for (auto &w : hid) if (w) w->show();
    if (g_mw->view()) g_mw->view()->reGL();
    g_regen_busy = busy0;
    return a;
}
}
int latheAskHook(LatheAsk *q) {
    if (g_qt_scripting || !g_mw) return cui_lathe_ask_script(q);
    if (QThread::currentThread() == qApp->thread()) return onGui(q);
    int a = 0; QMetaObject::invokeMethod(g_mw, [&] { a = onGui(q); }, Qt::BlockingQueuedConnection);   /* the op dialog's worker waits; its GUI thread runs an event loop */
    return a;
}
