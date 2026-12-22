#pragma once
// regenprogress.h - the progress window and the input hold of the op dialog's OK while the toolpath is computed on a
// worker thread (opdlg.cpp OpDialog::ok). Ours: Mastercam's own regeneration progress UI is NOT DECODED.
#include <QProgressDialog>
#include <QPushButton>
#include <QKeyEvent>
#include <QCloseEvent>
#include <QWindow>
#include <QPointer>
#include <QApplication>
#include <functional>
#include <climits>

// The window: Cancel button, Esc and the title bar's close all call onCancel; the window stays up (the computation
// stops at its next step) until the caller closes it. Not cancellable: the button shown disabled with a tooltip.
class RegenProgress : public QProgressDialog {
public:
    std::function<void()> onCancel;
    RegenProgress(QWidget *parent, bool cancellable, const QString &tip) : QProgressDialog(parent) {
        setWindowTitle("apprenticeCAM"); setLabelText("Regenerating toolpath...");   /* ours */
        setRange(0, 0); setAutoClose(false); setAutoReset(false);
        setMinimumDuration(INT_MAX);                   /* no automatic show: the caller shows it (QProgressDialog's own needs setValue) */
        setWindowModality(Qt::ApplicationModal);       /* when shown, Qt blocks every other window */
        QObject::disconnect(this, SIGNAL(canceled()), this, SLOT(cancel()));   /* Qt's own (string) connection: cancel() would hide it at once;
                                                                                 the button and the Esc QShortcut emit canceled() */
        connect(this, &QProgressDialog::canceled, this, [this] { fire(); });
        if (!cancellable) { auto *b = new QPushButton("Cancel"); b->setEnabled(false); b->setToolTip(tip); setCancelButton(b); }
        cancellable_ = cancellable;
    }
    void fire() { if (cancellable_ && onCancel) onCancel(); }
protected:
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) { e->accept(); fire(); return; } QProgressDialog::keyPressEvent(e); }
    void closeEvent(QCloseEvent *e) override { e->ignore(); fire(); }
    void reject() override { fire(); }
private:
    bool cancellable_ = true;
};

// The hold: every user input event (mouse, keys, wheel, shortcuts, drag and drop, window close) is dropped unless it
// goes to the progress window - a QWidget inside it or its QWindow (Qt delivers input to the QWidgetWindow first).
// A refused press (a mouse button, a key other than a modifier: Ctrl+S, File > Save's click) is not silent: the beep of a
// click beside a modal window, and onRefuse (the op dialog's OK shows its window then instead of after 400 ms).
extern QPointer<QWidget> g_ask_allow;                     // latheaskdlg.cpp
class InputHold : public QObject {
public:
    QWidget *allow = nullptr;
    int refused = 0;                                      // presses refused (tests)
    std::function<void()> onRefuse;
    static bool modifierKey(int k) { return k == Qt::Key_Control || k == Qt::Key_Shift || k == Qt::Key_Alt || k == Qt::Key_Meta || k == Qt::Key_AltGr || k == Qt::Key_Super_L || k == Qt::Key_Super_R; }
    bool eventFilter(QObject *o, QEvent *e) override {
        switch (e->type()) {
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick: case QEvent::MouseMove:
        case QEvent::KeyPress: case QEvent::KeyRelease: case QEvent::Wheel: case QEvent::Shortcut: case QEvent::ShortcutOverride:
        case QEvent::TouchBegin: case QEvent::TouchUpdate: case QEvent::TouchEnd: case QEvent::TabletPress: case QEvent::ContextMenu:
        case QEvent::DragEnter: case QEvent::DragMove: case QEvent::Drop: case QEvent::Close: {
            if (g_ask_allow) {                            /* a question of the computation (latheaskdlg.cpp): its window, or the main window for a pick */
                if (QWidget *w = qobject_cast<QWidget *>(o)) { if (w->window() == g_ask_allow) return false; }
                else if (QWindow *win = qobject_cast<QWindow *>(o)) { if (win == g_ask_allow->windowHandle()) return false; }
                else if (e->type() == QEvent::Shortcut || e->type() == QEvent::ShortcutOverride) {
                    QWidget *pw = qobject_cast<QWidget *>(o->parent()); if (pw && pw->window() == g_ask_allow) return false; }
            }
            if (allow) {
                if (QWidget *w = qobject_cast<QWidget *>(o)) { if (w->window() == allow) return false; }
                else if (QWindow *win = qobject_cast<QWindow *>(o)) { if (win == allow->windowHandle()) return false; }
                else if (e->type() == QEvent::Shortcut || e->type() == QEvent::ShortcutOverride) {   /* a QShortcut / QAction: its parent widget */
                    QWidget *pw = qobject_cast<QWidget *>(o->parent()); if (pw && pw->window() == allow) return false; }
            }
            if (e->type() == QEvent::Close) e->ignore();
            if (e->type() == QEvent::MouseButtonPress || (e->type() == QEvent::KeyPress && !static_cast<QKeyEvent *>(e)->isAutoRepeat() && !modifierKey(static_cast<QKeyEvent *>(e)->key()))) {
                refused++; QApplication::beep();          /* not silent (2026-12-21): a click / key the hold refuses (a Save among them) rings, */
                if (onRefuse) onRefuse();                 /* and the caller shows its progress window at once if it is not up yet */
            }
            return true; }
        default: return false;
        }
    }
};
