// flowdlg.h - the Flowline data dialog (mcmsurfres dialog 141, class CEditFlow; formats/surf_flowline.md K 2.5): the new-op step of the
// classic Surface Finish Flowline (core_ui cui_hooks.flow_data, cui_chain.c ms_flow_data).
#pragma once
#include "chaindlg.h"
#include <functional>
class QLineEdit; class QPushButton;

class FlowDataDlg : public FloatDlg {
    Q_OBJECT
public:
    explicit FlowDataDlg(QWidget *parent);
    // FUN_180045b20: the dialog shown modeless while a local event loop waits for OK / Cancel (get_event loop l.45833-45843)
    int run(int *F, int *G, double *E, int ndrive);
    void dump() const;
    std::function<void()> redraw;   // the view's redraw after the lines / arrows change
private:
    void finish(int ok);
    void show_();
    QLineEdit *tol_ = nullptr; QPushButton *plot_ = nullptr;
    int F_ = 0, G_ = 0, result_ = -1, ndrive_ = 0;
};
