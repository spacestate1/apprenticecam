// autodrilldlg - Auto Drill's sheet (mcmill CAutoDrl1: mcmillres templates 543 / 545 / 398 / 548) at its template positions; the state
// is core_ui cui_autodrill.c's.
#pragma once
#include "chaindlg.h"
#include <functional>
#include <vector>
class AutoDrillDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit AutoDrillDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void ok_(); void run(const std::function<void()> &fn);
    std::vector<std::function<void()>> fill_;       // each control takes its value / greying from the state
    bool filling_ = false;
};
