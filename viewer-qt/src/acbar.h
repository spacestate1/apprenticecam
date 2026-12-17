// acbar - the AutoCursor bar's widgets (mastercam.dll CAutoCursorBar, a CBCGPToolBar; core_ui cui_acbar.c holds its state and rules;
// formats/ui.md "AutoCursor bar"). Created by FUN_1800ecdb0 / FUN_1800ecae0: title opmanres 3340 "AutoCursor", ten buttons (table
// 0x1808648b0): 0xa038 X lock, 0xa039 X field, 0xa03a / 0xa03b Y, 0xa03c / 0xa03d Z, 0xa03e Fast Point, 0xa03f Settings, 0xa040 the
// override drop-down, 0xa041 Help.
#pragma once
#include <QWidget>
#include <functional>

class QLineEdit; class QToolButton; class QMenu;

class AcBar : public QWidget {
    Q_OBJECT
public:
    // RUN: a core call made with the view's GL context, then the window refreshed (MainWindow)
    AcBar(QWidget *parent, std::function<void(std::function<void()>)> run);
    void sync();                                       // the widgets from core_ui (texts, locks, enables, shown)
    void focusField(int axis);                         // FUN_1800f2b80: the field's edit focused, its text selected
    bool testClick(const QString &what);               // tests: x / y / z (lock buttons), fp, cfg, help, ov:N (a drop-down item)
    void dump() const;                                 // tests: the bar's state
    QLineEdit *field(int i) const { return ed_[i]; }
signals:
    void fastPoint();                                  // 0xa03e -> FUN_1800f0600 -> CFastPointDlg
    void settings();                                   // 0xa03f -> 0x80f8 -> doAutocursorDlg
    void focusView();                                  // the focus back to the graphics window (FUN_1800eded0 + SetFocus)
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    void command(int cmd);
    void place();
    void commitField(int i);
    void fieldKey(int i, int key);
    std::function<void(std::function<void()>)> run_;
    QToolButton *lk_[3] = {};
    QLineEdit *ed_[3] = {};
    QToolButton *fp_ = nullptr, *cfg_ = nullptr, *ov_ = nullptr, *help_ = nullptr;
    QMenu *ovMenu_ = nullptr;
    int upd_ = -1;
};
