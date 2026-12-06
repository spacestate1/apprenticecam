// lmiscdlg - the new Lathe misc op sheet (mclathe edit_lathe_operation with the op's one page: CLStockXfer 2525, CLStockFlip 2526, CLBarFeed 2527,
// CLChuckClamp 2528, CLTailstock 2529, CLSteadyRest 2530) at its template positions; every control is core_ui cui_lmisc.c's (LM_TPL + its bindings).
// One instance for every misc opcode (rebuilt when the opcode changes). formats/lathe_part_handling.md 9.
// CUST: the Custom Parameters dialog (template 2540, GetMiscOpCustomParams 0x1800ca3e0) the page's 766 button opens - shown while lmc_open.
#pragma once
#include "chaindlg.h"
#include <functional>
#include <QVector>


class LmiscDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit LmiscDialog(QWidget *parent, bool cust = false);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    struct Ctl { const LmTpl *c; QWidget *w; };
    void build(int opcode);
    void run(const std::function<void()> &fn);
    QVector<Ctl> ctls_; QWidget *page_ = nullptr; bool filling_ = false; int built_ = 0; bool cust_ = false;
public:
    bool cust() const { return cust_; }
};
