// boltdlg - the Bolt Circle dialog (mccadres dialog 10266, mccad BoltCircleDlg; the loop is OnBoltCircle 0x1800654d0): every control
// and rule is core_ui cui_bolt.c's (BC10266, bcd); formats/wireframe.md "Bolt Circle" (user decision BC-1). Shown while the loop
// runs, hidden while one of its picks runs (AfxSuspendWindow(dlg, 1, 6): SW_MINIMIZE in Mastercam).
#pragma once
#include "chaindlg.h"
#include <functional>
#include <QHash>
class QComboBox; class QAbstractButton; class QToolButton; class QWidget;

class BoltCircleDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit BoltCircleDialog(QWidget *parent);
    void refresh();
    void dump() const;
    bool testSet(const QString &key, const QString &v);   // tests: click=ID, combo=ID:TEXT (typed + focus out), sel=ID:INDEX, spin=ID:up|dn, spinkf=ID
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    QHash<int, QComboBox *> combo_; QHash<int, QToolButton *> spin_[2]; QHash<int, QAbstractButton *> btn_; QHash<int, QWidget *> ctl_;
    bool filling_ = false; int flipShown_ = -1, clueShown_ = 0;
    QString clueText_;                                       // tests: the last clue shown
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
};
