// startholedlg - Start Hole's dialog (mcmill CDrlStart, mcmillres template 732 "Drill start holes") at its template positions; the state is
// core_ui cui_starthole.c's.
#pragma once
#include "chaindlg.h"
#include <functional>
#include <vector>
class QTreeWidget;
class StartHoleDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit StartHoleDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void ok_(); void run(const std::function<void()> &fn);
    std::vector<std::function<void()>> fill_;
    bool filling_ = false;
    QTreeWidget *tree_ = nullptr;
};
