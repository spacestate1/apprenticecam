/* evalbox.h - the focus / click behaviour of Mastercam's EvaluatorBox (the number box of the WPF function panels: Rectangle's
 * Width / Height, Solid Extrude's Distance, Draft angle, Thin-wall Direction 1 / 2, Revolve's angles, Fillet's Radius ...) on a QLineEdit.
 * cncsoftware.controls.dll CNCSoftware.Controls.EvaluatorBox (ilspycmd 9.1, ~/mastercam-re/dotnet/cncsoftware.controls/
 * CNCSoftware.Controls/EvaluatorBox.cs; formats/ui.md "EvaluatorBox focus"):
 *   OnApplyTemplate (l.397-453): GotKeyboardFocus -> ValueTextBoxOnGotKeyboardFocus, PreviewMouseLeftButtonDown ->
 *   ValueTextBoxOnPreviewLeftMouseButtonDown;
 *   ValueTextBoxOnGotKeyboardFocus (l.541-544): valueTextBox.SelectAll() - every way the box gets the keyboard focus (click, Tab, code);
 *   ValueTextBoxOnPreviewLeftMouseButtonDown (l.546-553): a left press while the box does not have the keyboard focus is Handled (the
 *   TextBox never sees it: no caret placed, no drag selection) and the box is focused - so the first click leaves the whole text selected
 *   and typing replaces it; a press while it has the focus is the TextBox's own (caret / selection as usual).
 * Plain TextBoxes of the same panels (Name, the Extrude vector MaskedTextBox) are not EvaluatorBoxes and keep Qt's behaviour. */
#ifndef EVALBOX_H
#define EVALBOX_H
#include <QLineEdit>
#include <QEvent>
#include <QMouseEvent>
#include <QMetaObject>

struct EvalBoxFocus : QObject {
    explicit EvalBoxFocus(QLineEdit *le) : QObject(le) { le->installEventFilter(this); }
    bool eventFilter(QObject *o, QEvent *e) override {
        auto *le = static_cast<QLineEdit *>(o);
        if (e->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton && !le->hasFocus()) {
            le->setFocus(Qt::MouseFocusReason);       /* PreviewMouseLeftButtonDown: Handled = true; valueTextBox.Focus() */
            return true;
        }
        /* GotKeyboardFocus: SelectAll - queued, after QLineEdit's own focusInEvent */
        if (e->type() == QEvent::FocusIn) QMetaObject::invokeMethod(le, [le] { if (le->hasFocus()) le->selectAll(); }, Qt::QueuedConnection);
        return QObject::eventFilter(o, e);
    }
};
/* the EvaluatorBox behaviour on LE (owned by LE) */
inline void evalBoxFocus(QLineEdit *le) { new EvalBoxFocus(le); }
#endif
