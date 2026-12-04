// probedlg - the Probing dialog of a Probe op (mcproberes dialog 101; core_ui cui_probe.c, formats/probe.md 15): the program tree
// (Renishaw pvwProgramViewer, control 1001) and the property grid (pvwStatementViewer, control 1002) at the template's positions.
#pragma once
#include "chaindlg.h"
#include <functional>
class QTreeWidget; class QPushButton;

class ProbeDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ProbeDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    QTreeWidget *tree_ = nullptr, *grid_ = nullptr;
    bool filling_ = false;
};
