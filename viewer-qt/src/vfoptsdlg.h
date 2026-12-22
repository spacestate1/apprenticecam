// vfoptsdlg.h - Toolpaths manager > Backplot/Verify Options (mccore RunUBVSOptionsDlg: dialog 10455 with the property sheet's Stock page
// 25615 and Fixtures page 25616; core_ui cui_vfopts.c, formats/simulator.md 15).
#pragma once
#include "chaindlg.h"
#include <QHash>
class QTabWidget; class QTreeWidget; class QComboBox;

class VfOptionsDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit VfOptionsDialog(QWidget *parent);
    void refresh();                     // the controls from the core state (vfs / vff, vfo_en / vfo_checked)
    void dump() const;
signals:
    void changed();
private:
    void build(QWidget *page, const BsCtl *tpl, int pg);
    void editDone(unsigned id);
    QTabWidget *tabs_ = nullptr; QTreeWidget *list_ = nullptr; QComboBox *sm_ = nullptr;
    QHash<unsigned, QWidget *> ctl_[2];
    bool filling_ = false;
};
