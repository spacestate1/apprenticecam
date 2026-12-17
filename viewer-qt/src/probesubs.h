// probesubs - the dialogs the Probing dialog opens (core_ui cui_probedb.c, formats/probe_dialog.md 6, 7): "Select probe"
// (PP_resResources_EN dialog 14009), "Edit Probe" (14011) and Probe Configuration (mcproberes 103)
#pragma once
#include "chaindlg.h"
#include <functional>
class QPushButton; class QLabel; class QTreeWidget; class QLineEdit;

class ProbeDbDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ProbeDbDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn); int ask();
    QTreeWidget *list_ = nullptr; QPushButton *edit_ = nullptr, *create_ = nullptr, *del_ = nullptr, *adv_ = nullptr; bool filling_ = false;
};
class ProbeEditDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ProbeEditDialog(QWidget *parent);
    void refresh();
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    QTreeWidget *grid_ = nullptr; QLabel *msg_ = nullptr;
};
class ProbeCfgDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ProbeCfgDialog(QWidget *parent);
    void refresh();
signals:
    void changed();
private:
    void close(int ok);
    QLineEdit *path_[4] = {}, *dist_[2] = {};
};
