// lfacedlg - the new lathe op sheet (mclathe edit_lathe_operation 0x1801c7480: CLTpSheet with the tool page and the op's page) at its
// template positions; every control is core_ui cui_lface.c's (LF_CTLS Face 3911 / 5361, LF_CTLS_FIN Finish 2452 / 2454 and the Plunge Cut
// Parameters dialog 2456 as page 2: role, binding). One instance per opcode. formats/lathe.md 8 / 12.
#pragma once
#include "chaindlg.h"
#include <functional>
#include <QVector>
class QTabBar; class QTableWidget;

class LfaceDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit LfaceDialog(QWidget *parent, int opcode = 0x42);   /* LGRVOPT: the Grooving Options dialog 2476 (core_ui LF_GRVOPT) */
    enum { LGRVOPT = 0x144 };
    int opcode() const { return opcode_; }
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    struct Ctl { const LfCtl *c; QWidget *w; };
    void run(const std::function<void()> &fn);
    QVector<Ctl> ctls_; QWidget *page_[4] = {}; QTabBar *tabs_ = nullptr; QTableWidget *list_ = nullptr; bool filling_ = false;
    int opcode_ = 0x42; QWidget *okBtn_ = nullptr, *cancelBtn_ = nullptr;
};
